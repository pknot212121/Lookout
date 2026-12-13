struct GlobalUniforms {
    projectionMatrix: mat4x4f,
    viewMatrix: mat4x4f,

    //unused here
    cameraPos: vec3f,
    time: u32,
    viewportHeight: f32,
    planeSizePx: f32,
};

struct TileData {
    f: u32,
    z: u32,
    x: u32,
    y: u32,
    layer: u32,
};

@group(0) @binding(0) var<uniform> globalUniforms: GlobalUniforms;
@group(0) @binding(1) var<storage, read> tiles: array<TileData>;
@group(0) @binding(2) var myTexture: texture_2d_array<f32>;
@group(0) @binding(3) var mySampler: sampler;

const RADIUS: f32 = 100.0;

var<private> faceUp = array<vec3f, 6>(
    vec3f(0, 1, 0),   // Top
    vec3f(0, -1, 0),  // Bottom
    vec3f(1, 0, 0),   // Right
    vec3f(-1, 0, 0),  // Left
    vec3f(0, 0, 1),   // Front
    vec3f(0, 0, -1)   // Back
);

fn cubeToSphere(p: vec3f) -> vec3f {
    let p2 = p * p;
    return vec3f(
        p.x * sqrt(1.0 - p2.y * 0.5 - p2.z * 0.5 + (p2.y * p2.z) / 3.0),
        p.y * sqrt(1.0 - p2.z * 0.5 - p2.x * 0.5 + (p2.z * p2.x) / 3.0),
        p.z * sqrt(1.0 - p2.x * 0.5 - p2.y * 0.5 + (p2.x * p2.y) / 3.0)
    );
}

struct VertexInput {
    @builtin(instance_index) instanceIdx: u32,
    @location(0) position: vec2f,   // lokalne (x, y) w [0, 1]
};

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(flat) layer: u32,
};

@vertex
fn vs(in: VertexInput) -> VertexOutput {
    let tile = tiles[in.instanceIdx];
    let n = f32(1u << tile.z);
    let u = (f32(tile.x) + in.position.x) / n;
    let v = (f32(tile.y) + in.position.y) / n;

    let up = faceUp[tile.f];
    let axisA = vec3f(up.y, up.z, up.x);
    let axisB = cross(up, axisA);
    let pointOnCube = up + (u - 0.5) * 2.0 * axisA
                         + (v - 0.5) * 2.0 * axisB;

    let normal = normalize(cubeToSphere(pointOnCube));
    let worldPos = vec4f(normal * RADIUS, 1.0);

    var out: VertexOutput;
    out.position = globalUniforms.projectionMatrix * globalUniforms.viewMatrix * worldPos;
    out.uv = in.position;
    out.layer = tile.layer;
    return out;
}

@fragment
fn fs(in: VertexOutput) -> @location(0) vec4f {
    return textureSample(myTexture, mySampler, in.uv, in.layer);
}