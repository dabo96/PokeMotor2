#version 460 core
out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D depthTexture;
uniform mat4 invViewProj;
uniform vec3 cameraPos;
uniform vec3 lightDir;
uniform vec3 lightColor;
uniform float fogDensity;
uniform float fogHeight;
uniform float godRayIntensity;
uniform float scatterAnisotropy; // Henyey-Greenstein g parameter (0=isotropic, ~0.7=forward scatter)
uniform int numSteps;

// GI voxel radiance for indirect fog lighting
uniform sampler3D voxelRadiance;
uniform vec3 voxelGridMin;
uniform vec3 voxelGridMax;
uniform bool giEnabled;
uniform float giFogIntensity;

// Shadow attenuation along the view ray (per-step shadowmap sample). Without
// this, god rays scatter uniformly toward the sun regardless of occlusion —
// real god rays come from sunlight being BLOCKED by geometry. Cascade 0 is
// enough for typical near-camera fog.
uniform sampler2DShadow shadowMap;
uniform mat4 lightSpaceMatrix;
uniform bool shadowsEnabled;

// Heterogeneous density via 3D Perlin noise. Plain height-based fog reads as
// a uniform veil; Perlin-modulated density gives wisps and rolling structure.
uniform float fogNoiseScale;     // ~ 0.05 - 0.3 in world units
uniform float fogNoiseStrength;  // 0 = no modulation, 1 = full ±100%
uniform float uTime;             // seconds — scrolls the noise field

vec3 WorldPosFromDepth(float depth, vec2 uv) {
    vec4 clipPos = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 worldPos = invViewProj * clipPos;
    return worldPos.xyz / worldPos.w;
}

float HenyeyGreenstein(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265 * pow(1.0 + g2 - 2.0 * g * cosTheta, 1.5));
}

// 3D gradient hash → pseudo-random unit-ish vector per lattice corner.
vec3 PerlinHash3(vec3 p) {
    p = vec3(dot(p, vec3(127.1, 311.7,  74.7)),
             dot(p, vec3(269.5, 183.3, 246.1)),
             dot(p, vec3(113.5, 271.9, 124.6)));
    return -1.0 + 2.0 * fract(sin(p) * 43758.5453123);
}

// Perlin noise (Hermitian-smoothed trilinear interp of dot products with
// per-lattice gradient vectors). Matches the formulation in "Ray Tracing:
// The Next Week" chapter 4: `t² (3 - 2t)` smoothing on each axis.
float Perlin3D(vec3 p) {
    vec3 pi = floor(p);
    vec3 pf = fract(p);
    vec3 w = pf * pf * (3.0 - 2.0 * pf);

    float n000 = dot(PerlinHash3(pi + vec3(0,0,0)), pf - vec3(0,0,0));
    float n100 = dot(PerlinHash3(pi + vec3(1,0,0)), pf - vec3(1,0,0));
    float n010 = dot(PerlinHash3(pi + vec3(0,1,0)), pf - vec3(0,1,0));
    float n110 = dot(PerlinHash3(pi + vec3(1,1,0)), pf - vec3(1,1,0));
    float n001 = dot(PerlinHash3(pi + vec3(0,0,1)), pf - vec3(0,0,1));
    float n101 = dot(PerlinHash3(pi + vec3(1,0,1)), pf - vec3(1,0,1));
    float n011 = dot(PerlinHash3(pi + vec3(0,1,1)), pf - vec3(0,1,1));
    float n111 = dot(PerlinHash3(pi + vec3(1,1,1)), pf - vec3(1,1,1));

    return mix(
        mix(mix(n000, n100, w.x), mix(n010, n110, w.x), w.y),
        mix(mix(n001, n101, w.x), mix(n011, n111, w.x), w.y),
        w.z
    );
}

// Turbulence (multi-octave sum) — book §4: `Σ 2^-i · |noise(2^i p)|`.
// 3 octaves is enough for fog without over-graining.
float FogTurbulence(vec3 p) {
    float accum = 0.0;
    float weight = 1.0;
    vec3 tp = p;
    for (int i = 0; i < 3; ++i) {
        accum += weight * Perlin3D(tp);
        weight *= 0.5;
        tp *= 2.0;
    }
    return accum;
}

float FogDensityAtPoint(vec3 point) {
    float heightFactor = exp(-max(point.y, 0.0) / fogHeight);
    float base = fogDensity * heightFactor;

    if (fogNoiseStrength > 0.0) {
        // Scroll the noise field horizontally over time so fog visibly drifts.
        vec3 np = point * fogNoiseScale + vec3(uTime * 0.05, 0.0, uTime * 0.03);
        float n = FogTurbulence(np);
        // FogTurbulence is roughly [-1, +1]; remap and clamp so we modulate
        // base density by a factor in (1 - strength, 1 + strength).
        float mod_ = 1.0 + fogNoiseStrength * clamp(n, -1.0, 1.0);
        base *= max(mod_, 0.0);
    }
    return base;
}

// Sample cascade-0 shadow with a single tap (good enough for fog — the volume
// is integrating over many steps so per-sample fidelity matters less than for
// hard surface shadows).
float SampleFogShadow(vec3 worldPos) {
    if (!shadowsEnabled) return 1.0;
    vec4 lsp = lightSpaceMatrix * vec4(worldPos, 1.0);
    vec3 proj = lsp.xyz / lsp.w;
    proj = proj * 0.5 + 0.5;
    if (proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0 || proj.z > 1.0)
        return 1.0;
    return texture(shadowMap, vec3(proj.xy, proj.z - 0.001));
}

void main() {
    float depth = texture(depthTexture, TexCoords).r;

    if (depth >= 1.0) {
        FragColor = vec4(0.0);
        return;
    }

    vec3 worldPos = WorldPosFromDepth(depth, TexCoords);
    vec3 rayDir = normalize(worldPos - cameraPos);
    float rayLength = length(worldPos - cameraPos);

    float stepSize = rayLength / float(numSteps);
    vec3 stepVec = rayDir * stepSize;
    vec3 currentPos = cameraPos;

    float totalFog = 0.0;
    float totalLight = 0.0;
    vec3 totalIndirect = vec3(0.0);

    float cosTheta = dot(rayDir, -lightDir);
    float phase = HenyeyGreenstein(cosTheta, scatterAnisotropy);
    vec3 gridSize = voxelGridMax - voxelGridMin;

    for (int i = 0; i < numSteps; i++) {
        currentPos += stepVec;

        float density = FogDensityAtPoint(currentPos);
        totalFog += density * stepSize;
        float transmittance = exp(-totalFog);

        // Direct (god ray) contribution gated by shadowmap visibility — fog
        // particles in shadow do not scatter sunlight.
        float visibility = SampleFogShadow(currentPos);
        totalLight += density * transmittance * phase * stepSize * visibility;

        // Isotropic ambient inscatter (small but non-zero even in shadow).
        float isotropicFraction = (1.0 - scatterAnisotropy * scatterAnisotropy) * 0.08;
        vec3 ambientInscatter = lightColor * isotropicFraction * density * transmittance * stepSize;
        totalIndirect += ambientInscatter;

        if (giEnabled && density > 0.001) {
            vec3 voxelUV = (currentPos - voxelGridMin) / gridSize;
            if (all(greaterThanEqual(voxelUV, vec3(0.0))) && all(lessThanEqual(voxelUV, vec3(1.0)))) {
                vec3 indirectLight = textureLod(voxelRadiance, voxelUV, 3.0).rgb;
                totalIndirect += density * transmittance * indirectLight * stepSize;
            }
        }
    }

    float fogFactor = 1.0 - exp(-totalFog);
    vec3 fogColor = lightColor * totalLight * godRayIntensity + totalIndirect * giFogIntensity;
    FragColor = vec4(fogColor, fogFactor);
}
