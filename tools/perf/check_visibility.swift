import Foundation
// Runs converted light_vis_tiles compute shaders and verifies them against a CPU reference.
import Metal

setbuf(stdout, nil)
guard let gpu = MTLCreateSystemDefaultDevice() else { fatalError("no GPU") }
let queue = gpu.makeCommandQueue()!
let sm = gpu.makeSamplerState(descriptor: MTLSamplerDescriptor())!
// The baseline at 5338793f first reads depth. The material gather reads G-buffer 0 first.
// MoltenVKShaderConverter numbers these textures by first use. Both shaders bind
// the list at buffer 0 and the SceneUBO at buffer 1. Use reversed-depth shaders.
let files = Array(CommandLine.arguments.dropFirst())
guard files.count == 2 else { fatalError("usage: check_visibility before.metal after.metal") }
let stages = try files.map { file -> MTLComputePipelineState in
  let src = try String(contentsOfFile: file, encoding: .utf8)
  let kernel = try gpu.makeLibrary(source: src, options: nil).makeFunction(name: "main0")!
  return try gpu.makeComputePipelineState(function: kernel)
}
print(gpu.name, files)
func texture(_ w: Int, _ h: Int, _ f: MTLPixelFormat) -> MTLTexture {
  let d = MTLTextureDescriptor.texture2DDescriptor(
    pixelFormat: f, width: w, height: h, mipmapped: false)
  d.storageMode = .shared
  d.usage = .shaderRead
  return gpu.makeTexture(descriptor: d)!
}
let scene = gpu.makeBuffer(length: 65536, options: .storageModeShared)!
// SceneUBO offsets for rt_flags, rt_params, viewport and lp_flags are 64, 80, 160 and 12064 bytes.
let flags = scene.contents().bindMemory(to: UInt32.self, capacity: 16384)
// "last" puts the only qualifying pixel at the final valid texel of each tile.
let pattern = ["sky", "terrain", "mixed", "dense", "last", "random"]
for (w, h) in [(1, 1), (35, 17), (513, 303), (1920, 1080), (3840, 2160)] {
  let depth = texture(w, h, .r32Float)
  let color = texture(w, h, .rgba8Unorm)
  flags[40] = Float(w).bitPattern
  flags[41] = Float(h).bitPattern
  flags[42] = (1 / Float(w)).bitPattern
  flags[43] = (1 / Float(h)).bitPattern
  var g0 = [UInt32](repeating: 0, count: w * h)
  var z = [Float](repeating: 0, count: w * h)
  for mode in pattern.indices {
    for side in [8, 16] {
      let sun = mode % 2 == 0
      flags[16] = sun ? 1 : 0
      flags[23] = Float(1).bitPattern
      flags[12064 / 4] = side == 16 ? 16384 : 0
      let tw = (w + side - 1) / side
      let th = (h + side - 1) / side
      let cap = tw * th
      var occupied = [Bool](repeating: false, count: cap)
      var rng: UInt32 = 35
      for y in 0..<h {
        for x in 0..<w {
          let i = y * w + x
          rng = rng &* 1_664_525 &+ 1_013_904_223
          let mat: UInt32
          switch mode {
          case 0: mat = 0
          case 1: mat = 8
          case 2: mat = (x / 31 + y / 47) % 4 == 0 || rng % 59 == 0 ? 2 : 8
          case 3: mat = 1
          case 4:
            mat =
              (x == w - 1 || x % side == side - 1) && (y == h - 1 || y % side == side - 1) ? 18 : 8
          default: mat = (rng >> 16) % 24
          }
          let sky = mode == 0 || (mode == 5 && (rng & 7) < 3)
          let empty = mode == 5 && rng % 11 == 0
          g0[i] = (mat << 24) | (empty ? 0 : 0x104030)
          z[i] = sky ? 0 : 0.03
          if !sky && !empty && ((1...4).contains(mat) || (9...18).contains(mat)) {
            occupied[(y / side) * tw + x / side] = true
          }
        }
      }
      var expected = [UInt32]()
      for i in occupied.indices where occupied[i] {
        expected.append(UInt32(i % tw) | UInt32(i / tw) << 12 | UInt32(sun ? 3 : 1) << 24)
      }
      let region = MTLRegionMake2D(0, 0, w, h)
      g0.withUnsafeBytes {
        color.replace(
          region: region, mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: 4 * w)
      }
      z.withUnsafeBytes {
        depth.replace(
          region: region, mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: 4 * w)
      }
      let list = gpu.makeBuffer(length: (cap + 12) * 4, options: .storageModeShared)!
      let header = list.contents().bindMemory(to: UInt32.self, capacity: cap + 12)
      var times = stages.map { _ in [Double]() }
      let reps = w < 1000 ? 1 : 36
      for rep in 0..<reps {
        for j in stages.indices {
          let k = (j + rep) % stages.count
          let g0Index = 1 - k
          for (i, u) in [256, 0, 1, 0, 256, 0, 4, 0].enumerated() { header[i] = UInt32(u) }
          if rep == 0 { for i in 8..<(cap + 12) { header[i] = UInt32.max } }
          let cmd = queue.makeCommandBuffer()!
          let e = cmd.makeComputeCommandEncoder()!
          e.setComputePipelineState(stages[k])
          e.setTexture(depth, index: 1 - g0Index)
          e.setTexture(color, index: g0Index)
          e.setSamplerState(sm, index: 0)
          e.setSamplerState(sm, index: 1)
          e.setBuffer(list, offset: 0, index: 0)
          e.setBuffer(scene, offset: 0, index: 1)
          e.dispatchThreadgroups(
            MTLSize(width: (tw + 7) / 8, height: (th + 7) / 8, depth: 1),
            threadsPerThreadgroup: MTLSize(width: 8, height: 8, depth: 1))
          e.endEncoding()
          cmd.commit()
          cmd.waitUntilCompleted()
          if let err = cmd.error { fatalError(err.localizedDescription) }
          if rep == 0 {
            let count = expected.count
            let rows = (count + 255) / 256
            let extra = Array(UnsafeBufferPointer(start: header, count: 8)).map { Int($0) }
            if extra != [256, rows, 1, count, 256, rows, 4, 0] || header[count + 8] != UInt32.max {
              fatalError(
                "wrong count or bounds: \(files[k]) \(w)x\(h) \(mode) \(side) got \(extra) expected \(count)"
              )
            }
            let actual = UnsafeBufferPointer(start: header + 8, count: count).sorted()
            precondition(actual == expected, "tile mismatch")
          }
          if rep >= 5 { times[k].append((cmd.gpuEndTime - cmd.gpuStartTime) * 1e6) }
        }
      }
      if reps > 1 {
        print(w, side, pattern[mode], "us", times.map { Int($0.sorted()[15].rounded()) })
      }
    }
  }
}
print("All cases matched")
