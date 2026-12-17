// Run the converted hiz_build.comp on Metal and compare every output texel
// with the source rectangle it overlaps. Build instructions in docs/SHADERS.md.
import Foundation
import Metal

guard CommandLine.arguments.count == 3, ["reversed", "standard"].contains(CommandLine.arguments[2]) else {
    fatalError("Usage: check_hiz hiz_build.metal reversed|standard")
}
guard let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue() else {
    fatalError("A Metal device is required")
}
let reversed = CommandLine.arguments[2] == "reversed"
let source = try String(contentsOfFile: CommandLine.arguments[1], encoding: .utf8)
let library = try device.makeLibrary(source: source, options: nil)
let pipeline = try device.makeComputePipelineState(function: library.makeFunction(name: "main0")!)
let sampler = device.makeSamplerState(descriptor: MTLSamplerDescriptor())!

func texture(_ width: Int, _ height: Int) -> MTLTexture {
    let descriptor = MTLTextureDescriptor.texture2DDescriptor(
        pixelFormat: .r32Float, width: width, height: height, mipmapped: false)
    descriptor.storageMode = .shared
    descriptor.usage = [.shaderRead, .shaderWrite]
    return device.makeTexture(descriptor: descriptor)!
}

func overlap(_ index: Int, _ src: Int, _ dst: Int) -> Range<Int> {
    let start = index * src / dst
    let end = ((index + 1) * src + dst - 1) / dst
    return start..<end
}

func check(_ width: Int, _ height: Int) -> Int {
    let input = texture(width, height)
    var samples = [Float](repeating: 0, count: width * height)
    for i in samples.indices {
        samples[i] = Float((i * 6937 + 79) % 1009) / 1009
    }
    samples.withUnsafeBytes {
        input.replace(region: MTLRegionMake2D(0, 0, width, height), mipmapLevel: 0,
                      withBytes: $0.baseAddress!, bytesPerRow: width * 4)
    }
    var checked = 0
    for mode in 0...3 {
        // Higher levels use Vulkan mip dimensions. The initial reduction rounds up.
        let bias = mode == 0 ? 0 : 1
        let w = max(1, (width + bias) / 2), h = max(1, (height + bias) / 2)
        let output = texture(w, h)
        let pair = w % 2 == 0 && h % 2 == 0
        let next = texture(max(w / 2, 1), max(h / 2, 1))
        let commands = queue.makeCommandBuffer()!
        let encoder = commands.makeComputeCommandEncoder()!
        encoder.setComputePipelineState(pipeline)
        // MoltenVKShaderConverter assigns output first and the two sources next.
        encoder.setTexture(output, index: 0)
        encoder.setTexture(input, index: 1)
        encoder.setTexture(input, index: 2)
        encoder.setTexture(next, index: 3)
        encoder.setSamplerState(sampler, index: 0)
        var info = SIMD4<Int32>(Int32(mode), Int32(width), Int32(height), pair ? 1 : 0)
        encoder.setBytes(&info, length: 16, index: 0)
        encoder.dispatchThreadgroups(MTLSize(width: (w + 7) / 8, height: (h + 7) / 8, depth: 1),
                                     threadsPerThreadgroup: MTLSize(width: 8, height: 8, depth: 1))
        encoder.endEncoding()
        commands.commit()
        commands.waitUntilCompleted()
        precondition(commands.status == .completed, String(describing: commands.error))
        var result = [Float](repeating: 0, count: w * h)
        result.withUnsafeMutableBytes {
            output.getBytes($0.baseAddress!, bytesPerRow: w * 4,
                            from: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0)
        }
        for y in 0..<h {
            for x in 0..<w {
                var expected: Float = 0
                for sy in overlap(y, height, h) {
                    for sx in overlap(x, width, w) {
                        var depth = samples[sy * width + sx]
                        if mode == 1 && reversed { depth = 1 - depth }
                        if mode == 2 { depth = depth > 0 ? 0.05 / depth : 1e30 }
                        expected = max(expected, depth)
                    }
                }
                let actual = result[y * w + x]
                precondition(abs(actual - expected) <= 1e-6 * expected,
                    "Mode \(mode), \(width)x\(height) at \(x),\(y) expected \(expected), got \(actual)")
            }
        }
        checked += w * h
        if pair {
            var reduced = [Float](repeating: 0, count: next.width * next.height)
            reduced.withUnsafeMutableBytes {
                next.getBytes($0.baseAddress!, bytesPerRow: next.width * 4,
                              from: MTLRegionMake2D(0, 0, next.width, next.height), mipmapLevel: 0)
            }
            for y in 0..<next.height {
                for x in 0..<next.width {
                    let i = y * 2 * w + x * 2
                    let expected = max(result[i], result[i+1], result[i+w], result[i+w+1])
                    precondition(reduced[y * next.width + x] == expected, "Fused mip mismatch")
                }
            }
            checked += reduced.count
        }
    }
    return checked
}

let sizes = [(1, 1), (1, 17), (39, 1), (5, 3), (16, 16), (12, 20), (101, 64), (84, 51),
             (1921, 1081), (1279, 719), (1920, 1080), (2560, 1440), (3840, 2160)]
let total = sizes.reduce(0) { $0 + check($1.0, $1.1) }
print("\(device.name) checked \(total) values with \(CommandLine.arguments[2]) depth")
