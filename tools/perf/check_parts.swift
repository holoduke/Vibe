// Compare compiled mesh_part_cull shaders with a synthetic city. No Hi-Z inputs are required.
import Foundation
import Metal

guard let gpu = MTLCreateSystemDefaultDevice() else { fatalError("no GPU") }
let queue = gpu.makeCommandQueue()!
let sources = CommandLine.arguments.dropFirst()
guard sources.count == 2 else { fatalError("usage: check_parts before.metal after.metal") }
let stages = try sources.map { path -> (MTLComputePipelineState, Int) in
    let src = try String(contentsOfFile: path, encoding: .utf8)
    let fn = try gpu.makeLibrary(source: src, options: nil).makeFunction(name: "main0")!
    // The converter indexes buffers by first use. The command buffer is last in both versions.
    return (try gpu.makeComputePipelineState(function: fn), src.contains("kernel void main0(constant") ? 0 : 1)
}
func buffer(_ words: Int) -> MTLBuffer {
    let b = gpu.makeBuffer(length: words * 4, options: .storageModeShared)!
    memset(b.contents(), 0, words * 4)
    return b
}
let n = 16381
let color = 16 + 5*n, depth = color + 10*n, end = depth + 10*n
let pc = buffer(56), parts = buffer(n*24), cmd = buffer(end + 1)
let c = pc.contents().bindMemory(to: Float.self, capacity: 56)
let p = parts.contents().bindMemory(to: UInt32.self, capacity: n*24)
let out = cmd.contents().bindMemory(to: UInt32.self, capacity: end + 1)
let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r32Float, width: 1, height: 1, mipmapped: false)
desc.textureType = .type2DArray
desc.arrayLength = 2
desc.usage = .shaderRead
let hiz = gpu.makeTexture(descriptor: desc)!
let sampler = gpu.makeSamplerState(descriptor: MTLSamplerDescriptor())!
c[0] = 1 // the X plane is the only one needed for these scenes
c[27] = 512
c[28] = Float(n)
c[52] = Float(color)
c[53] = Float(depth)
for i in 0..<n {
    let o = i*24
    let x = Float(i % 101) - 50
    for j in 0..<3 {
        p[o+j] = (j == 0 ? x-1 : -1.0).bitPattern
        p[o+4+j] = (j == 0 ? x+1 : 1.0).bitPattern
    }
    p[o+8] = 900
    p[o+9] = 21
    p[o+10] = 300
    p[o+12] = 57
    p[o+13] = 150
    p[o+15] = (i%5 == 0 ? 0 : 8) | (i%7 == 0 ? 16 : 0) | (i%3 == 0 ? 32 : 0)
    p[o+16] = Float(i%3).bitPattern
    p[o+20] = UInt32(i*1000)
    p[o+21] = UInt32(i*500)
}
func list(_ start:Int, _ count:Int) -> [[UInt32]] {
    precondition(count <= 2*n)
    return (0..<count).map { Array(UnsafeBufferPointer(start: out+start+5*$0, count:5)) }
        .sorted { $0[4] < $1[4] }
}
print(gpu.name, n, "parts")
for scene in ["mixed","hidden","visible","noLOD","shadow"] {
    let shadow = scene == "shadow"
    c[3] = scene == "hidden" ? -60 : (scene == "visible" ? 60 : 0)
    c[30] = scene == "noLOD" ? 0 : 1
    var times = [[Double](),[Double]()]
    var reference = [[UInt32]]()
    var counters = [UInt32]()
    for rep in 0..<37 {
        for step in 0...1 {
            let k = rep == 0 ? step : (step+rep)%2
            let (stage, pcIndex) = stages[k]
            let stats = rep == 0 && k == 1
            c[54] = (shadow ? 1 : 0) + (stats ? 2 : 0)
            memset(out,0,64)
            if rep < 2 { memset(out+16,255,(end-15)*4) }
            let cb = queue.makeCommandBuffer()!
            let e = cb.makeComputeCommandEncoder()!
            e.setComputePipelineState(stage)
            e.setBuffer(pc, offset:0, index:pcIndex)
            e.setBuffer(parts, offset:0, index:1-pcIndex)
            e.setBuffer(cmd, offset:0, index:2)
            e.setTexture(hiz,index:0)
            e.setSamplerState(sampler,index:0)
            e.dispatchThreadgroups(MTLSize(width:(n+63)/64,height:1,depth:1),
                                   threadsPerThreadgroup:MTLSize(width:64,height:1,depth:1))
            e.endEncoding()
            cb.commit()
            cb.waitUntilCompleted()
            if let error = cb.error { fatalError(error.localizedDescription) }
            if rep < 2 {
                let header = Array(UnsafeBufferPointer(start:out,count:16))
                if rep == 0 && k == 0 { counters = header }
                if k == 0 || stats {
                    precondition(header == counters && out[0] == n)
                } else {
                    for i in 0..<16 { precondition(out[i] == ((i == 11 || i == 12) ? counters[i] : 0)) }
                }
                let fixed = Array(UnsafeBufferPointer(start:out+16, count:5*n))
                let draws = [fixed] + list(color,Int(out[11])) + list(depth,Int(out[12]))
                if rep == 0 && k == 0 { reference = draws }
                precondition(draws == reference && out[end] == UInt32.max)
            }
            if rep >= 6 { times[k].append((cb.gpuEndTime-cb.gpuStartTime)*1e6) }
        }
    }
    print(scene,"draws",counters[11],counters[12],"us",times.map { Int($0.sorted()[15].rounded()) })
}
print("All commands and counters matched")
