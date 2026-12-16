// Check the compiled motion-tile and focus passes against the previous shaders.
// Convert with MoltenVKShaderConverter first. See docs/SHADERS.md.
import Foundation
import Metal

setbuf(stdout, nil)
guard let gpu = MTLCreateSystemDefaultDevice() else { fatalError("no GPU") }
let queue = gpu.makeCommandQueue()!
let sm = gpu.makeSamplerState(descriptor: MTLSamplerDescriptor())!
guard CommandLine.arguments.count == 4, ["motion", "focus"].contains(CommandLine.arguments[1])
else {
  fatalError("usage: check_post_fx motion|focus before.metal after.metal")
}
let variants = Array(CommandLine.arguments.dropFirst(2))
let stages = try variants.map { name -> MTLComputePipelineState in
  let source = try String(contentsOfFile: name, encoding: .utf8)
  let kernel = try gpu.makeLibrary(source: source, options: nil).makeFunction(name: "main0")!
  return try gpu.makeComputePipelineState(function: kernel)
}
func texture(_ w: Int, _ h: Int, _ f: MTLPixelFormat) -> MTLTexture {
  let d = MTLTextureDescriptor.texture2DDescriptor(
    pixelFormat: f, width: w, height: h, mipmapped: false)
  d.storageMode = .shared
  d.usage = [.shaderRead, .shaderWrite]
  return gpu.makeTexture(descriptor: d)!
}
print(gpu.name, variants)
if CommandLine.arguments[1] == "focus" {
  // Texture indices below are the ones assigned by the converter, in order of first use.
  // Compare coverage with and without filtering the sky mask and depth.
  print("radius, signed circle, near coverage [before, after including sky, after colour only]")
  let samplerConfig = MTLSamplerDescriptor()
  samplerConfig.minFilter = .linear
  samplerConfig.magFilter = .linear
  let linear = gpu.makeSamplerState(descriptor: samplerConfig)!
  let w = 43
  let h = 19
  let n = w * h
  let area = MTLRegionMake2D(0, 0, w, h)
  let images = [MTLPixelFormat.rgba16Float, .rg32Float, .rgba16Float, .rg32Float, .rgba16Float].map
  { texture(w, h, $0) }
  func upload<T>(_ data: [T], _ i: Int) {
    data.withUnsafeBytes {
      images[i].replace(
        region: area, mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: 8 * w)
    }
  }
  func read<T>(_ i: Int, _ initial: T) -> [T] {
    var a = [T](repeating: initial, count: n * 8 / MemoryLayout<T>.size)
    a.withUnsafeMutableBytes {
      images[i].getBytes($0.baseAddress!, bytesPerRow: 8 * w, from: area, mipmapLevel: 0)
    }
    return a
  }
  upload(Array(repeating: [Float(0.75), Float(0.375)], count: n).flatMap { $0 }, 1)
  for radius: Float in [1, 3.5, 12] {
    for coc: Float in [0, -0.01, -radius, radius] {
      var colors = [Float16](repeating: 0, count: n * 4)
      for i in 0..<n {
        colors[4 * i] = Float16(i % 2)
        colors[4 * i + 1] = 0.5
        colors[4 * i + 2] = 0.25
        colors[4 * i + 3] = Float16(coc)
      }
      upload(colors, 0)
      var alpha = [Float]()
      var reference: [Float16] = []
      for (v, on) in [(0, true), (1, true), (1, false)] {
        for i in 2...4 { upload([Float](repeating: .nan, count: n * 2), i) }
        if !on { upload([Float](repeating: -1, count: n * 2), 3) }
        let p: [Float] = [Float(w), Float(h), radius, on ? 1 : 0]
        let cmd = queue.makeCommandBuffer()!
        let c = cmd.makeComputeCommandEncoder()!
        c.setComputePipelineState(stages[v])
        for i in images.indices { c.setTexture(images[i], index: i) }
        for i in 0...1 { c.setSamplerState(linear, index: i) }
        p.withUnsafeBytes { c.setBytes($0.baseAddress!, length: $0.count, index: 0) }
        c.dispatchThreadgroups(
          MTLSize(width: (w + 7) / 8, height: (h + 7) / 8, depth: 1),
          threadsPerThreadgroup: MTLSize(width: 8, height: 8, depth: 1))
        c.endEncoding()
        cmd.commit()
        cmd.waitUntilCompleted()
        if let e = cmd.error { fatalError(e.localizedDescription) }
        let color = read(2, Float16(0))
        let near = read(4, Float16(0))
        let depth = read(3, Float(0))
        precondition(depth.allSatisfy { abs($0 - (on ? 0.375 : -1)) < 0.0001 })
        precondition(color.allSatisfy { $0.isFinite } && near.allSatisfy { $0.isFinite })
        precondition((0..<n).allSatisfy { abs(Float(color[4 * $0 + 3]) - (on ? 0.75 : 0)) < 0.001 })
        if v == 1 {
          if on { reference = near } else { precondition(near == reference) }
          if coc == -0.01 {
            precondition((0..<n).allSatisfy { near[4 * $0 + 3] > 0 && near[4 * $0 + 3] < 0.04 })
          }
          if coc >= 0 { precondition((0..<n).allSatisfy { near[4 * $0 + 3] == 0 }) }
          if coc == -radius { precondition((0..<n).allSatisfy { near[4 * $0 + 3] == 1 }) }
        }
        alpha.append(Float(near[3]))
      }
      print(radius, coc, alpha)
    }
  }

  exit(0)
}

var errors = 0
for (w, h) in [(1, 1), (107, 71), (511, 313), (1920, 1080), (3840, 2160)] {
  let tw = (w + 15) / 16
  let th = (h + 15) / 16
  let mv = texture(w, h, .rg16Float)
  let dep = texture(w, h, .r32Float)
  let dst = texture(tw, th, .rg16Float)
  let region = MTLRegionMake2D(0, 0, w, h)
  // Still, moving, rotating camera, opposing equal speeds on alternate sampled rows.
  for mode in 0..<4 {
    var seed: UInt32 = 35
    var motion = [UInt16](repeating: 0, count: w * h * 2)
    var depth = [Float](repeating: 0, count: w * h)
    for i in depth.indices {
      seed = seed &* 1_664_525 &+ 1_013_904_223
      depth[i] = i < w * h / 4 || seed % 13 == 0 ? 0 : 0.002
      if mode != 0 {
        motion[i * 2] =
          Float16(
            mode == 3
              ? ((i / w / 2) % 2 == 0 ? 0.125 : -0.125) : Float(Int(seed % 200) - 100) / 2000
          )
          .bitPattern
        motion[i * 2 + 1] =
          Float16(mode == 3 ? 0 : Float(Int((seed >> 16) % 200) - 100) / 3000).bitPattern
      }
    }
    motion.withUnsafeBytes {
      mv.replace(region: region, mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: 4 * w)
    }
    depth.withUnsafeBytes {
      dep.replace(region: region, mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: 4 * w)
    }
    let p: [Float] = [Float(tw), Float(th), Float(w), Float(h)]
    // PostFxData.mb at float 40, followed by DoF and both transforms.
    var u = [Float](repeating: 0, count: 144)
    u[40] = 0.25
    u[41] = 48
    u[42] = mode == 2 ? 1 : 0
    u[43] = 4
    for j in [48, 64] { for k in 0..<4 { u[j + 5 * k] = 1 } }
    u[62] = 1
    u[75] = 1
    u[72] = 0.01
    var results = [[UInt16]]()
    var times = variants.map { _ in [Double]() }
    let reps = w < 1000 ? 1 : 36
    for rep in 0..<reps {
      for j in variants.indices {
        let v = (j + rep) % variants.count
        if rep == 0 {
          // Make missing writes on an edge group impossible to hide by reusing the output.
          let poison = [UInt16](repeating: v == 0 ? 0x7e00 : 0x7fff, count: tw * th * 2)
          poison.withUnsafeBytes {
            dst.replace(
              region: MTLRegionMake2D(0, 0, tw, th), mipmapLevel: 0,
              withBytes: $0.baseAddress!, bytesPerRow: 4 * tw)
          }
        }
        let cmd = queue.makeCommandBuffer()!
        let c = cmd.makeComputeCommandEncoder()!
        c.setComputePipelineState(stages[v])
        c.setTexture(mv, index: 0)
        c.setTexture(dep, index: 1)
        c.setTexture(dst, index: 2)
        c.setSamplerState(sm, index: 0)
        c.setSamplerState(sm, index: 1)
        p.withUnsafeBytes { c.setBytes($0.baseAddress!, length: $0.count, index: 0) }
        u.withUnsafeBytes { c.setBytes($0.baseAddress!, length: $0.count, index: 1) }
        let sw = [8, 4][v]
        let sh = [8, 2][v]
        c.dispatchThreadgroups(
          MTLSize(width: (tw + sw - 1) / sw, height: (th + sh - 1) / sh, depth: 1),
          threadsPerThreadgroup: MTLSize(width: 8, height: 8, depth: 1))
        c.endEncoding()
        cmd.commit()
        cmd.waitUntilCompleted()
        if let err = cmd.error { fatalError(err.localizedDescription) }
        if rep == 0 {
          var r = [UInt16](repeating: 0, count: tw * th * 2)
          r.withUnsafeMutableBytes {
            dst.getBytes(
              $0.baseAddress!, bytesPerRow: tw * 4, from: MTLRegionMake2D(0, 0, tw, th),
              mipmapLevel: 0)
          }
          if !r.allSatisfy({ Float16(bitPattern: $0).isFinite }) {
            fatalError("unwritten or invalid velocity")
          }
          results.append(r)
          if r != results[0] {
            print(
              w, h, mode, variants[v], "differences", zip(r, results[0]).filter { $0 != $1 }.count)
            errors += 1
          }
        }
        if rep >= 5 { times[v].append((cmd.gpuEndTime - cmd.gpuStartTime) * 1e6) }
      }
    }
    if reps > 1 { print(w, h, mode, "us", times.map { Int($0.sorted()[15].rounded()) }) }
  }
}
print(errors, "different cases")
exit(errors == 0 ? 0 : 1)
