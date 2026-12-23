struct GlobalUniforms
{
    projectionMatrix: mat4x4f,
    viewMatrix: mat4x4f,

    // This is for horizon culling
    // No real performance reason for that but planes are
    // rendered after tiles so planes from the other side of the
    // earth would show otherwise
    cameraPos: vec3f,

    // This is for stable angle extarpolation
    // TODO: replace it with kalman filters later
    time: u32,

    // This is for calculating the current plane size
    viewportHeight: f32,
    viewportWidth: f32,

    planeSizePx: f32,
    selectedPlane: u32,
};

// Content of the instance buffer
struct Plane
{
    lon: f32, // radians
    lat: f32, // radians
    heading: f32, // radians

    // in rad/s
    speed: f32,
    alt: f32, // meters

    // last measurement time
    t0: u32,
    icao: u32,
};

@group(0) @binding(0) var<uniform> globals: GlobalUniforms;
@group(0) @binding(1) var<storage, read> planes: array<Plane>;
@group(0) @binding(2) var planeTex: texture_2d<f32>;
@group(0) @binding(3) var planeSampler: sampler;
@group(0) @binding(4) var airportTex: texture_2d<f32>;
@group(0) @binding(5) var histTex: texture_2d<f32>;

const RADIUS = 100.0;

struct VertexOutput
{
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(flat) icao: u32,
};

@vertex
fn vs(@builtin(vertex_index) vertexIdx: u32, @builtin(instance_index) instanceIdx: u32) -> VertexOutput
{
    let plane = planes[instanceIdx];
    let p0 = vec3f(
        cos(plane.lat) * cos(plane.lon),
        sin(plane.lat),
        cos(plane.lat) * sin(plane.lon)
    );

    let east = vec3(-sin(plane.lon), 0.0, cos(plane.lon));
    let north = cross(east, p0);
    let f0 = north * cos(plane.heading) + east * sin(plane.heading);

    // extrapolation
    var dt = globals.time - plane.t0;
    if (globals.time < plane.t0)
    {
        dt = 0;
    }
    let d = plane.speed * f32(dt);
    let p = p0*cos(d) + f0*sin(d);
    let fwd = normalize(f0*cos(d) - p0*sin(d));
    let right = normalize(cross(fwd, p));

    // Vertex coordinates
    let c = vec2f(f32(vertexIdx & 1u), f32(vertexIdx >> 1u)) * 2.0 - 1.0;

    let viewProj = globals.projectionMatrix * globals.viewMatrix;
    let centerClip = viewProj * vec4f(p * RADIUS, 1.0);

    let camDist = length(globals.cameraPos);
    let height = camDist - RADIUS;

    // Computing the size of the plane
    var halfSize = globals.planeSizePx * centerClip.w / (globals.projectionMatrix[1][1] * globals.viewportHeight);
    if (height > 20.0)
    {
        halfSize /= (height/20.0);
    }
    if (plane.icao == 0xFFFFFFFEu || plane.icao == 0xFFFFFFFDu)
    {
        halfSize *= 4;
    }
    if (plane.icao == globals.selectedPlane)
    {
        halfSize *= 1.5;
    }

    let world = normalize(p * RADIUS + (right * c.x + fwd * c.y) * halfSize) * RADIUS;

    var out: VertexOutput;
    out.position = viewProj * vec4f(world, 1.0);
    out.uv = vec2f(c.x * 0.5 + 0.5, 0.5 - c.y * 0.5);
    out.icao = plane.icao;

    // horizon culling -> just move them out of the frustrum
    if (dot(p, globals.cameraPos) < RADIUS)
    {
        out.position = vec4f(2.0, 2.0, 2.0, 1.0);
    }

    return out;
}

@fragment
fn fs(in: VertexOutput) -> @location(0) vec4f
{
    let planeColor = textureSample(planeTex, planeSampler, in.uv);
    let airportColor = textureSample(airportTex, planeSampler, in.uv);
    let histColor = textureSample(histTex, planeSampler, in.uv);

    if (in.icao == 0xFFFFFFFEu) { return airportColor * vec4f(0.4, 1.0, 0.4, 1.0); }
    if (in.icao == 0xFFFFFFFDu) { return airportColor * vec4f(1.0, 0.7, 0.2, 1.0); }
    if (in.icao == 0xFFFFFFFCu) { return histColor * vec4f(1.0, 0.7, 0.2, 1.0); }

    if (in.icao == globals.selectedPlane)
    {
        return vec4f(1.0, 0.0, 0.0, planeColor.a);
    }
    return planeColor;
}
