// Exercise the shared display sampler through the post-copy compute pass.
// Convert the native and resolve variants with MoltenVKShaderConverter as in docs/SHADERS.md.
import Foundation
import Metal

guard let gpu = MTLCreateSystemDefaultDevice(), let queue = gpu.makeCommandQueue() else {
  fatalError("Metal device required")
}
guard CommandLine.arguments.count == 3 else {
  fatalError("usage: check_display_sample post_copy.metal post_copy_resolve.metal")
}
func pipeline(_ path: String) throws -> MTLComputePipelineState {
  let src = try String(contentsOfFile: path, encoding: .utf8)
  let lib = try gpu.makeLibrary(source: src, options: nil)
  return try gpu.makeComputePipelineState(function: lib.makeFunction(name: "main0")!)
}
let original = try pipeline(CommandLine.arguments[1])
let scaled = try pipeline(CommandLine.arguments[2])
let desc = MTLSamplerDescriptor()
desc.minFilter = .linear
desc.magFilter = .linear
let sampler = gpu.makeSamplerState(descriptor: desc)!
typealias Pixel = SIMD4<Float16>

func texture(_ w: Int, _ h: Int) -> MTLTexture {
  let d = MTLTextureDescriptor.texture2DDescriptor(
    pixelFormat: .rgba16Float, width: w, height: h, mipmapped: false)
  d.storageMode = .shared
  d.usage = [.shaderRead, .shaderWrite]
  return gpu.makeTexture(descriptor: d)!
}

func run(_ stage: MTLComputePipelineState, _ input: MTLTexture, _ w: Int, _ h: Int) -> [Pixel] {
  let output = texture(w, h)
  let cmd = queue.makeCommandBuffer()!
  let encoder = cmd.makeComputeCommandEncoder()!
  encoder.setComputePipelineState(stage)
  encoder.setTexture(output, index: 0)
  encoder.setTexture(input, index: 1)
  encoder.setSamplerState(sampler, index: 0)
  var pc = SIMD4<Float>(Float(w), Float(h), 0, 0)
  encoder.setBytes(&pc, length: 16, index: 0)
  encoder.dispatchThreadgroups(
    MTLSize(width: (w+7)/8, height: (h+7)/8, depth: 1),
    threadsPerThreadgroup: MTLSize(width: 8, height: 8, depth: 1))
  encoder.endEncoding()
  cmd.commit()
  cmd.waitUntilCompleted()
  if let error = cmd.error { fatalError(error.localizedDescription) }
  var pixels = [Pixel](repeating: .zero, count: w*h)
  pixels.withUnsafeMutableBytes {
    output.getBytes($0.baseAddress!, bytesPerRow: 8*w, from: MTLRegionMake2D(0,0,w,h), mipmapLevel: 0)
  }
  return pixels
}

// Intersect the display pixel with every covered source texel independently.
func box(_ x: Int, _ y: Int, _ sx: Double, _ sy: Double, _ pixels: [Pixel], _ stride: Int) -> Double {
  let l = Double(x)*sx, r = Double(x+1)*sx, t = Double(y)*sy, b = Double(y+1)*sy
  var sum = 0.0
  for j in Int(t)..<min(pixels.count / stride, Int(ceil(b))) {
    for i in Int(l)..<min(stride, Int(ceil(r))) {
      let dx = min(r,Double(i+1)) - max(l,Double(i))
      let dy = min(b,Double(j+1)) - max(t,Double(j))
      sum += Double(pixels[j*stride+i].x)*dx*dy
    }
  }
  return sum/(sx*sy)
}

print(gpu.name)
for (iw, ih, w, h) in [(1,1,1,1), (317,179,317,179), (47,23,95,47), (93,55,121,71),
                       (120,70,96,56), (144,84,96,56), (171,93,97,53),
                       (192,112,96,56), (240,140,96,56), (1,129,1,65)] {
  let input = texture(iw, ih)
  for sky in [true,false] {
    var pixels = [Pixel]()
    for i in 0..<(iw*ih) {
      let x = i%iw, y = i/iw
      let value = Float16((x+y)%2)
      let alpha = sky ? Float16((x*3+y)%4+1)*0.25 : 0
      pixels.append(Pixel(value, 0.375, 4, alpha))
    }
    pixels.withUnsafeBytes {
      input.replace(region: MTLRegionMake2D(0,0,iw,ih), mipmapLevel: 0,
                    withBytes: $0.baseAddress!, bytesPerRow: 8*iw)
    }
    let old = run(original, input, w, h)
    let new = run(scaled, input, w, h)
    if sky || (iw == w && ih == h) {
      precondition(old == new, "native colour or sky coverage changed")
      continue
    }
    var worst = 0.0, sum = 0.0, base = 0.0
    for i in 0..<(w*h) {
      let p = new[i]
      precondition(p.x >= 0 && p.x <= 1 && abs(p.y-0.375) <= 0.001 && p.z == 4 && p.w == 0)
      if iw < w || ih < h { continue }
      let ref = box(i%w, i/w, Double(iw)/Double(w), Double(ih)/Double(h), pixels, iw)
      let err = abs(Double(p.x)-ref)
      worst = max(worst, err)
      sum += err
      base += abs(Double(old[i].x)-ref)
    }
    if iw < w || ih < h {
      precondition(old != new, "edge reconstruction was skipped")
      continue
    }
    precondition(worst < 0.005, "area filter deviates from reference")
    precondition(sum <= base + 0.001, "area filter lost accuracy")
    print(iw, ih, "to", w, h, "mean absolute area error before/after", base/Double(w*h), sum/Double(w*h))
  }
}
print("Display sampling checks passed")
