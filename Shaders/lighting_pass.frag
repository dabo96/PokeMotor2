#version 460 core
layout(location = 0) out vec4 FragColor;
in vec2 TexCoords;

// GI MRT output — disabled by default to avoid driver issues with unwritten MRT outputs.
// The Renderer writes GI data via a separate copy pass when temporal GI is active.
// To re-enable: uncomment the next line (requires glDrawBuffers(2,...) in LightingPass).
// layout(location = 1) out vec4 FragGI;

// Previous frame's temporally-filtered GI (blended with current frame)
uniform sampler2D giFilteredPrev;
uniform bool giTemporalEnabled;

// G-Buffer
uniform sampler2D gPosition;
uniform sampler2D gNormal;
uniform sampler2D gAlbedo;
uniform sampler2D gEmissive;

// IBL
uniform samplerCube irradianceMap;
uniform samplerCube prefilterMap;
uniform sampler2D brdfLUT;
uniform bool iblEnabled;

// Camera
uniform vec3 viewPos;

// Cel-shading
uniform int celBands;

// Rim Lighting
uniform bool rimEnabled;
uniform vec3 rimColor;
uniform float rimPower;
uniform float rimIntensity;

// Subsurface Scattering
uniform vec3 sssTintColor;

// Ambient override (from day/night cycle)
uniform vec3 ambientColor;

// Voxel Cone Tracing (GI) — Anisotropic 6-face radiance (near cascade)
uniform sampler3D voxelRadiancePosX;
uniform sampler3D voxelRadianceNegX;
uniform sampler3D voxelRadiancePosY;
uniform sampler3D voxelRadianceNegY;
uniform sampler3D voxelRadiancePosZ;
uniform sampler3D voxelRadianceNegZ;
uniform sampler3D voxelOpacity;
uniform bool vxgiEnabled;
uniform vec3 voxelGridMin;
uniform vec3 voxelGridMax;
uniform int voxelResolution;

// Far cascade (clipmap level 1) — lower resolution, larger coverage
uniform sampler3D voxelFarRadiancePosX;
uniform sampler3D voxelFarRadianceNegX;
uniform sampler3D voxelFarRadiancePosY;
uniform sampler3D voxelFarRadianceNegY;
uniform sampler3D voxelFarRadiancePosZ;
uniform sampler3D voxelFarRadianceNegZ;
uniform sampler3D voxelFarOpacity;
uniform bool clipmapEnabled;
uniform vec3 voxelFarGridMin;
uniform vec3 voxelFarGridMax;
uniform int voxelFarResolution;

// SDF Ray-Traced Shadows + AO
uniform sampler2D sdfShadowAO;
uniform bool sdfShadowsEnabled;

// Global SDF for cone occlusion + SSR fallback hint
uniform sampler3D globalSDF;
uniform vec3 sdfGridMin;
uniform vec3 sdfGridMax;
uniform int sdfResolution;

// GI intensity controls
uniform float giDiffuseIntensity;
uniform float giSpecularIntensity;

// Screen-space tracing
uniform sampler2D contactShadowTex;
uniform bool contactShadowEnabled;
uniform sampler2D ssrTex;
uniform bool ssrEnabled;

// Debug visualization (0=off, 1=albedo, 2=metallic, 3=roughness, 4=normals, 5=AO, 6=IBL specular only)
uniform int debugView;

// Cascaded Shadow Maps
uniform bool shadowsEnabled;
uniform sampler2DShadow shadowMap0;
uniform sampler2DShadow shadowMap1;
uniform sampler2DShadow shadowMap2;
uniform mat4 lightSpaceMatrices[3];
uniform float cascadeSplits[3];
uniform mat4 viewMatrix;

// CSM QoL (C4)
uniform bool csmFadeEnabled;
uniform float shadowFarPlane;
uniform bool normalOffsetEnabled;
uniform float normalOffsetScale;

// Directional Light
struct DirLight {
    vec3 direction;
    vec3 color;
    float intensity;
};
uniform DirLight dirLight;

// Point Lights
struct PointLight {
    vec3 position;
    vec3 color;
    float intensity;
};
#define MAX_POINT_LIGHTS 32
uniform PointLight pointLights[MAX_POINT_LIGHTS];
uniform int numPointLights;

// Spot Lights
struct SpotLight {
    vec3 position;
    vec3 direction;
    vec3 color;
    float intensity;
    float cutOff;
    float outerCutOff;
};
#define MAX_SPOT_LIGHTS 16
uniform SpotLight spotLights[MAX_SPOT_LIGHTS];
uniform int numSpotLights;

// ---------- Constants ----------

const float PI = 3.14159265359;

// ---------- PBR Functions ----------

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float num = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;
    return num / denom;
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 FresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness) {
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// ---------- Multi-Scattering BRDF (Kulla-Conty) ----------
// Compensates for energy lost by single-scattering Cook-Torrance at high roughness.
// Uses the BRDF LUT to estimate single-scatter energy Ess.

vec3 MultiScatterCompensation(vec3 F0, float NdotV, float roughness) {
    vec2 brdf = texture(brdfLUT, vec2(NdotV, roughness)).rg;
    float Ess = brdf.x + brdf.y; // single-scatter energy (from split-sum)
    float Ems = 1.0 - Ess;       // energy lost to multi-scatter

    // Average Fresnel reflectance (integral over hemisphere)
    vec3 Favg = F0 + (1.0 - F0) / 21.0;

    // Multi-scatter Fresnel (energy that bounces multiple times in microfacets)
    vec3 Fms = Favg * Favg * Ems / (1.0 - Favg * (1.0 - Ess));

    return Fms; // additive term for both direct and indirect specular
}

// ---------- Specular Occlusion (Lagarde/Frostbite) ----------
// Reduces specular reflections in geometrically occluded areas.
// Without this, shiny surfaces in corners/crevices reflect too much.

float SpecularOcclusion(float NdotV, float ao, float roughness) {
    return clamp(pow(NdotV + ao, exp2(-16.0 * roughness - 1.0)) - 1.0 + ao, 0.0, 1.0);
}

// ---------- Stylized Lighting Ramp ----------
// Softens the Lambert terminator for a more stylized/anime look.
// celBands = 0: soft ramp (half-lambert inspired, energy-preserving)
// celBands >= 2: progressive cel-shading with band quantization

float StylizedRamp(float NdotL) {
    if (celBands >= 2) {
        // Progressive cel-shading: smooth transition between bands
        float bands = float(celBands);
        float stepped = floor(NdotL * bands) / bands;
        float frac = fract(NdotL * bands);
        float smoothEdge = smoothstep(0.0, 0.15, frac);
        return mix(stepped, stepped + 1.0 / bands, smoothEdge);
    }

    // Default: soft ramp — slightly warmer shadow transition than raw Lambert
    // Smoothstep creates a softer terminator, matching Pokemon/stylized aesthetic
    return smoothstep(0.0, 1.0, NdotL);
}

// Quantize specular for cel-shading stability.
// Prevents specular vibration at band boundaries by stepping the specular
// intensity directly, rather than relying on stepped NdotL to gate it.
float StylizedSpecular(float specIntensity) {
    if (celBands >= 2) {
        float specBands = max(float(celBands) * 0.5, 2.0);
        float stepped = floor(specIntensity * specBands) / specBands;
        float frac = fract(specIntensity * specBands);
        float smoothEdge = smoothstep(0.0, 0.2, frac);
        return mix(stepped, stepped + 1.0 / specBands, smoothEdge);
    }
    return specIntensity;
}

// ---------- Bump Terminator Shadowing (Conty et al, Ray Tracing Gems Ch 12) ----------
// GGX G1 shadowing parametrised by the divergence between the geometric (smooth) normal
// and the bumped (normal-mapped) normal. Fixes the hard "bump terminator" line where
// strongly bumped surfaces meet grazing light. Returns 1.0 when there's no divergence,
// fades toward 0 as θ_d (real vs bump) grows and the light grazes.

float BumpAlpha2(vec3 geomN, vec3 bumpN) {
    float cos_d = min(abs(dot(geomN, bumpN)), 1.0);
    float cos2_d = max(cos_d * cos_d, 1e-6);
    float tan2_d = (1.0 - cos2_d) / cos2_d;
    return clamp(0.125 * tan2_d, 0.0, 1.0);  // α² = tan²(θ_d) / 8
}

float BumpShadowing(vec3 geomN, vec3 L, float bumpAlpha2) {
    float cos_i = max(abs(dot(geomN, L)), 1e-6);
    float cos2_i = cos_i * cos_i;
    float tan2_i = (1.0 - cos2_i) / cos2_i;
    return 2.0 / (1.0 + sqrt(1.0 + bumpAlpha2 * tan2_i));
}

// ---------- PBR Lighting Calculation ----------

vec3 CalculatePBR(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic,
                  float roughness, float sssAmount, vec3 multiScatter,
                  vec3 geomN, float bumpAlpha2) {
    vec3 H = normalize(V + L);

    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, metallic);

    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;

    // Multi-scattering compensation: scale by NDF envelope so energy is added
    // where the single-scatter lobe lives, not as a flat boost
    specular *= (1.0 + multiScatter);

    // Stylized specular attenuation: rough non-metals (ceramic, wood, fabric)
    // scatter light broadly — dampen the concentrated Cook-Torrance highlight
    // to match the softer aesthetic of the engine
    float roughDamp = mix(1.0, max(1.0 - roughness * roughness * 2.0, 0.15), 1.0 - metallic);
    specular *= roughDamp;

    vec3 kS = F;
    vec3 kD = vec3(1.0) - kS;
    kD *= 1.0 - metallic;

    float NdotL = max(dot(N, L), 0.0);

    // Stylized lighting ramp
    float rampedNdotL = StylizedRamp(NdotL);

    // Bump terminator shadowing: attenuates diffuse where bumped normal diverges
    // strongly from the geometric normal AND the light grazes. ~1.0 elsewhere.
    float bumpG = BumpShadowing(geomN, L, bumpAlpha2);

    vec3 diffuse = kD * albedo / PI * bumpG;

    // Subsurface scattering: wrap lighting with colored tint
    vec3 sssContrib = vec3(0.0);
    if (sssAmount > 0.0) {
        float rawNdotL = dot(N, L);
        float wrap = sssAmount;
        float wrapDiffuse = max(0.0, (rawNdotL + wrap) / (1.0 + wrap));
        float wrapRamped = StylizedRamp(wrapDiffuse);
        float sssExtra = max(wrapRamped - rampedNdotL, 0.0);
        sssContrib = albedo * sssTintColor * sssExtra * radiance * 2.0;
    }

    // When cel-shading is active, specular uses its own quantized ramp
    // to prevent vibration at diffuse band boundaries
    vec3 specContrib;
    if (celBands >= 2) {
        float specLum = max(specular.r, max(specular.g, specular.b));
        float quantizedLum = StylizedSpecular(clamp(specLum * NdotL, 0.0, 1.0));
        specContrib = (specLum > 0.001) ?
            specular * (quantizedLum / specLum) * radiance :
            vec3(0.0);
    } else {
        specContrib = specular * radiance * rampedNdotL;
    }

    return diffuse * radiance * rampedNdotL + specContrib + sssContrib;
}

// ---------- SDF Helpers ----------

float SampleGlobalSDF(vec3 worldPos) {
    vec3 uv = (worldPos - sdfGridMin) / (sdfGridMax - sdfGridMin);
    if (any(lessThan(uv, vec3(0.0))) || any(greaterThan(uv, vec3(1.0)))) {
        return length(sdfGridMax - sdfGridMin) * 0.5;
    }
    return texture(globalSDF, uv).r;
}

// ---------- Voxel Cone Tracing (Anisotropic) ----------

vec3 WorldToVoxelUV(vec3 worldPos) {
    return (worldPos - voxelGridMin) / (voxelGridMax - voxelGridMin);
}

// Far cascade sampling helpers
vec3 WorldToFarVoxelUV(vec3 worldPos) {
    return (worldPos - voxelFarGridMin) / (voxelFarGridMax - voxelFarGridMin);
}

vec3 SampleAnisoFar(vec3 uv, vec3 dir, float mip) {
    float wPosX = max(dir.x, 0.0);
    float wNegX = max(-dir.x, 0.0);
    float wPosY = max(dir.y, 0.0);
    float wNegY = max(-dir.y, 0.0);
    float wPosZ = max(dir.z, 0.0);
    float wNegZ = max(-dir.z, 0.0);

    vec3 result = vec3(0.0);
    result += textureLod(voxelFarRadiancePosX, uv, mip).rgb * wPosX;
    result += textureLod(voxelFarRadianceNegX, uv, mip).rgb * wNegX;
    result += textureLod(voxelFarRadiancePosY, uv, mip).rgb * wPosY;
    result += textureLod(voxelFarRadianceNegY, uv, mip).rgb * wNegY;
    result += textureLod(voxelFarRadiancePosZ, uv, mip).rgb * wPosZ;
    result += textureLod(voxelFarRadianceNegZ, uv, mip).rgb * wNegZ;

    return result;
}

vec3 SampleAniso(vec3 uv, vec3 dir, float mip) {
    float wPosX = max(dir.x, 0.0);
    float wNegX = max(-dir.x, 0.0);
    float wPosY = max(dir.y, 0.0);
    float wNegY = max(-dir.y, 0.0);
    float wPosZ = max(dir.z, 0.0);
    float wNegZ = max(-dir.z, 0.0);

    vec3 result = vec3(0.0);
    result += textureLod(voxelRadiancePosX, uv, mip).rgb * wPosX;
    result += textureLod(voxelRadianceNegX, uv, mip).rgb * wNegX;
    result += textureLod(voxelRadiancePosY, uv, mip).rgb * wPosY;
    result += textureLod(voxelRadianceNegY, uv, mip).rgb * wNegY;
    result += textureLod(voxelRadiancePosZ, uv, mip).rgb * wPosZ;
    result += textureLod(voxelRadianceNegZ, uv, mip).rgb * wNegZ;

    return result;
}

// Per-pixel hash for stochastic jitter (deterministic, no texture needed)
float HashPixel(vec2 uv, float seed) {
    vec3 p = vec3(uv * 1237.0, seed * 71.0);
    p = fract(p * vec3(443.8975, 397.2973, 491.1871));
    p += dot(p, p.yzx + 19.19);
    return fract(p.x * p.y * p.z);
}

vec4 TraceCone(vec3 origin, vec3 direction, float aperture, float maxDist) {
    vec3 gridSize = voxelGridMax - voxelGridMin;
    float voxelSize = gridSize.x / float(voxelResolution);

    vec3 colorAcc = vec3(0.0);
    float occAcc = 0.0;

    // Jitter initial distance per-pixel to break grid-aligned banding
    float jitter = HashPixel(TexCoords, dot(direction, vec3(1.0, 2.0, 3.0)));
    float dist = voxelSize * (2.0 + jitter * 0.5);

    // SDF transition distance: separate near-field (voxel-only) from far-field (SDF-assisted)
    float sdfTransition = voxelSize * 8.0;

    // --- Phase 1: Near-field (no SDF, just voxel tracing) ---
    float phase1MaxDist = sdfShadowsEnabled ? min(sdfTransition, maxDist) : maxDist;

    while (dist < phase1MaxDist && occAcc < 0.95) {
        vec3 samplePos = origin + direction * dist;
        vec3 uv = WorldToVoxelUV(samplePos);

        if (any(lessThan(uv, vec3(0.0))) || any(greaterThan(uv, vec3(1.0)))) {
            if (clipmapEnabled) break;
            else { dist = maxDist; break; }
        }

        float diameter = 2.0 * aperture * dist;
        float mipLevel = log2(max(diameter / voxelSize, 1.0));

        vec3 radiance = SampleAniso(uv, direction, mipLevel);
        float opacity = textureLod(voxelOpacity, uv, mipLevel).r;

        float a = opacity * (1.0 - occAcc);
        colorAcc += radiance * a;
        occAcc += a;

        float step = max(diameter * 0.5, voxelSize);
        dist += step;
    }

    // --- Phase 2: Far-field with SDF assistance (reduced warp divergence) ---
    if (sdfShadowsEnabled && dist < maxDist && occAcc < 0.95) {
        while (dist < maxDist && occAcc < 0.95) {
            vec3 samplePos = origin + direction * dist;

            // Try near cascade first, then far cascade
            vec3 uv = WorldToVoxelUV(samplePos);
            bool inNear = !(any(lessThan(uv, vec3(0.0))) || any(greaterThan(uv, vec3(1.0))));

            vec3 radiance;
            float opacity;
            float diameter = 2.0 * aperture * dist;
            float effVoxelSize;

            if (inNear) {
                float mipLevel = log2(max(diameter / voxelSize, 1.0));
                radiance = SampleAniso(uv, direction, mipLevel);
                opacity = textureLod(voxelOpacity, uv, mipLevel).r;
                effVoxelSize = voxelSize;
            } else if (clipmapEnabled) {
                vec3 farUV = WorldToFarVoxelUV(samplePos);
                if (any(lessThan(farUV, vec3(0.0))) || any(greaterThan(farUV, vec3(1.0)))) break;
                float farVoxelSize = (voxelFarGridMax.x - voxelFarGridMin.x) / float(voxelFarResolution);
                float mipLevel = log2(max(diameter / farVoxelSize, 1.0));
                radiance = SampleAnisoFar(farUV, direction, mipLevel);
                opacity = textureLod(voxelFarOpacity, farUV, mipLevel).r;
                effVoxelSize = farVoxelSize;
            } else {
                break;
            }

            // SDF occlusion + step acceleration (all threads take this path)
            float sdfDist = SampleGlobalSDF(samplePos);
            if (sdfDist < 0.0) {
                opacity = max(opacity, 1.0);
            }

            float a = opacity * (1.0 - occAcc);
            colorAcc += radiance * a;
            occAcc += a;

            float step = max(diameter * 0.5, effVoxelSize);
            step = max(step, sdfDist * 0.8);
            dist += step;
        }
    }
    // --- Phase 3: Clipmap continuation without SDF (when SDF disabled but clipmap enabled) ---
    else if (!sdfShadowsEnabled && clipmapEnabled && dist < maxDist && occAcc < 0.95) {
        while (dist < maxDist && occAcc < 0.95) {
            vec3 samplePos = origin + direction * dist;
            vec3 farUV = WorldToFarVoxelUV(samplePos);
            if (any(lessThan(farUV, vec3(0.0))) || any(greaterThan(farUV, vec3(1.0)))) break;

            float farVoxelSize = (voxelFarGridMax.x - voxelFarGridMin.x) / float(voxelFarResolution);
            float diameter = 2.0 * aperture * dist;
            float mipLevel = log2(max(diameter / farVoxelSize, 1.0));

            vec3 radiance = SampleAnisoFar(farUV, direction, mipLevel);
            float opacity = textureLod(voxelFarOpacity, farUV, mipLevel).r;

            float a = opacity * (1.0 - occAcc);
            colorAcc += radiance * a;
            occAcc += a;

            float step = max(diameter * 0.5, farVoxelSize);
            dist += step;
        }
    }

    return vec4(colorAcc, occAcc);
}

// Diffuse: 6 wide cones around normal → indirect diffuse + voxel AO
// 1 central cone along N + 5 side cones in a uniform corona at 60° from N.
// This provides much better hemisphere coverage than 4 cones, reducing banding
// and asymmetric GI artifacts on surfaces with lateral normals.
vec4 VoxelConeTraceDiffuse(vec3 worldPos, vec3 N) {
    vec3 up = abs(N.y) < 0.99 ? vec3(0,1,0) : vec3(1,0,0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);

    // 60° from normal: cos(60°) = 0.5, sin(60°) = 0.866
    const float SIDE_COS = 0.5;
    const float SIDE_SIN = 0.866;

    // 5 side cones evenly distributed at 72° intervals around N
    vec3 dirs[6];
    dirs[0] = N;
    for (int i = 0; i < 5; i++) {
        float angle = float(i) * (2.0 * PI / 5.0);
        vec3 tangentDir = cos(angle) * T + sin(angle) * B;
        dirs[1 + i] = normalize(N * SIDE_COS + tangentDir * SIDE_SIN);
    }

    // Round 5 E4: central gets a bit more weight to cover the apex ring that
    // 5 side cones at 60° don't fully sample. Sum still = 1.00 (0.30 + 5×0.14).
    float weights[6] = float[6](0.30, 0.14, 0.14, 0.14, 0.14, 0.14);

    float aperture = 0.577;
    float maxDist = length(voxelGridMax - voxelGridMin) * 0.5;
    float voxelSize = (voxelGridMax.x - voxelGridMin.x) / float(voxelResolution);

    // Push origin along normal to clear the surface's own voxel layer.
    // With conservative rasterization active (Round 2 A2), voxel coverage is
    // gap-free so the cones don't re-enter the surface — 1 voxel is enough.
    // Keep the jitter (Hash-based) to break grid-aligned banding artifacts.
    float originJitter = HashPixel(TexCoords, 7.31) * 0.3;
    float baseOffset = 1.0 + originJitter;
    vec3 origin = worldPos + N * voxelSize * baseOffset;

    vec3 indirect = vec3(0.0);
    float voxelAO = 0.0;
    for (int i = 0; i < 6; i++) {
        vec4 cone = TraceCone(origin, dirs[i], aperture, maxDist);
        indirect += cone.rgb * weights[i];
        voxelAO += cone.a * weights[i];
    }
    return vec4(indirect, 1.0 - voxelAO);
}

// Specular: 1 narrow cone along reflection → indirect specular
// Round 5 E7: aperture = roughness² (Crassin-style). At roughness=0 → 0.02
// (~1° half-angle, near-mirror). At roughness=1 → 1.0 (45° half), much
// more physically reasonable than tan(roughness*π/4) which gives 90° at full rough.
vec4 VoxelConeTraceSpecular(vec3 worldPos, vec3 N, vec3 R, float roughness) {
    float aperture = max(roughness * roughness, 0.02);
    float maxDist = length(voxelGridMax - voxelGridMin) * 0.5;
    float voxelSize = (voxelGridMax.x - voxelGridMin.x) / float(voxelResolution);

    // Jitter origin to break grid-aligned banding (same approach as VoxelConeTraceDiffuse).
    // Without jitter, a static camera samples the 128³ voxel grid at identical positions
    // each frame, producing visible bands on specular highlights.
    float originJitter = HashPixel(TexCoords, 13.7) * 0.3;
    vec3 origin = worldPos + N * voxelSize * (2.0 + originJitter);

    return TraceCone(origin, R, aperture, maxDist);
}

// ---------- Cascaded Shadow Mapping ----------

// 16-sample Poisson disk for smooth shadow edges
const vec2 poissonDisk[16] = vec2[](
    vec2(-0.94201624, -0.39906216), vec2( 0.94558609, -0.76890725),
    vec2(-0.09418410, -0.92938870), vec2( 0.34495938,  0.29387760),
    vec2(-0.91588581,  0.45771432), vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543,  0.27676845), vec2( 0.97484398,  0.75648379),
    vec2( 0.44323325, -0.97511554), vec2( 0.53742981, -0.47373420),
    vec2(-0.26496911, -0.41893023), vec2( 0.79197514,  0.19090188),
    vec2(-0.24188840,  0.99706507), vec2(-0.81409955,  0.91437590),
    vec2( 0.19984126,  0.78641367), vec2( 0.14383161, -0.14100790)
);

// Interleaved Gradient Noise — low-discrepancy per-pixel hash, ideal for TAA convergence
float InterleavedGradientNoise(vec2 screenPos) {
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(screenPos, magic.xy)));
}

float SampleShadowMap(sampler2DShadow smap, mat4 lsm, vec3 fragPosWorld, vec3 normal, vec3 lightDir) {
    // Normal offset bias (C4): push sample along surface normal at grazing angles
    float NdotL = max(dot(normal, lightDir), 0.0);
    vec3 samplePos = fragPosWorld;
    if (normalOffsetEnabled) {
        float offsetMag = normalOffsetScale * sqrt(1.0 - NdotL * NdotL);
        samplePos += normal * offsetMag;
    }

    vec4 fragPosLight = lsm * vec4(samplePos, 1.0);
    vec3 projCoords = fragPosLight.xyz / fragPosLight.w;
    projCoords = projCoords * 0.5 + 0.5;

    if (projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0 ||
        projCoords.z > 1.0)
        return 1.0;

    vec2 texelSize = 1.0 / vec2(textureSize(smap, 0));

    // Slope-scaled bias (reduced when normal offset is active)
    float bias = normalOffsetEnabled ?
        max(0.001 * (1.0 - NdotL), 0.0003) :
        max(0.003 * (1.0 - NdotL), 0.0005);
    float biasedDepth = projCoords.z - bias;

    // Per-pixel rotation of Poisson disk eliminates structured noise patterns.
    // IGN distributes the noise uniformly so TAA converges to smooth shadows.
    float angle = InterleavedGradientNoise(gl_FragCoord.xy) * 6.283185;
    float s = sin(angle);
    float c = cos(angle);
    mat2 rotation = mat2(c, s, -s, c);

    float shadow = 0.0;
    float radius = 3.0;
    for (int i = 0; i < 16; i++) {
        vec2 offset = (rotation * poissonDisk[i]) * texelSize * radius;
        shadow += texture(smap, vec3(projCoords.xy + offset, biasedDepth));
    }
    return shadow / 16.0;
}

float CalculateShadow(vec3 fragPosWorld) {
    if (!shadowsEnabled) return 1.0;

    vec4 fragPosView = viewMatrix * vec4(fragPosWorld, 1.0);
    float depth = -fragPosView.z;
    vec3 N = normalize(texture(gNormal, TexCoords).rgb);
    vec3 L = normalize(-dirLight.direction);

    // Beyond shadow range: fully lit
    float farPlane = csmFadeEnabled ? shadowFarPlane : 100.0;
    if (depth >= farPlane) return 1.0;

    // Hard cascade selection by depth — one cascade per pixel.
    // Each cascade has its own lightView matrix (different center), so blending
    // between cascades creates shadow duplicates at different positions.
    float shadow;
    if (depth < cascadeSplits[0])
        shadow = SampleShadowMap(shadowMap0, lightSpaceMatrices[0], fragPosWorld, N, L);
    else if (depth < cascadeSplits[1])
        shadow = SampleShadowMap(shadowMap1, lightSpaceMatrices[1], fragPosWorld, N, L);
    else
        shadow = SampleShadowMap(shadowMap2, lightSpaceMatrices[2], fragPosWorld, N, L);

    if (csmFadeEnabled) {
        // Inter-cascade boundary softening: fade shadow toward 1.0 near split edges
        float fadeWidth = 0.08;

        float t01 = cascadeSplits[0];
        float half01 = t01 * fadeWidth;
        if (depth > t01 - half01 && depth < t01 + half01) {
            float blend = smoothstep(t01 - half01, t01 + half01, depth);
            float fade = 1.0 - abs(blend - 0.5) * 2.0;
            shadow = mix(shadow, 1.0, fade * 0.3);
        }

        float t12 = cascadeSplits[1];
        float half12 = t12 * fadeWidth;
        if (depth > t12 - half12 && depth < t12 + half12) {
            float blend = smoothstep(t12 - half12, t12 + half12, depth);
            float fade = 1.0 - abs(blend - 0.5) * 2.0;
            shadow = mix(shadow, 1.0, fade * 0.3);
        }

        // Far edge fade: dissolve shadows over last 15% of range
        float farFadeStart = farPlane * 0.85;
        if (depth > farFadeStart) {
            float farFade = smoothstep(farFadeStart, farPlane, depth);
            shadow = mix(shadow, 1.0, farFade);
        }
    }

    return shadow;
}

// ---------- Main ----------

void main() {
    vec3 FragPos = texture(gPosition, TexCoords).rgb;
    float metallic = texture(gPosition, TexCoords).a;
    vec3 rawNormal = texture(gNormal, TexCoords).rgb;
    float roughness = texture(gNormal, TexCoords).a;
    vec3 albedo = texture(gAlbedo, TexCoords).rgb;
    float matAO = texture(gAlbedo, TexCoords).a;

    // Debug views
    if (debugView == 10) { FragColor = vec4(1.0, 0.0, 0.0, 1.0); return; }
    if (debugView == 1) { FragColor = vec4(albedo, 1.0); return; }
    if (debugView == 2) { FragColor = vec4(vec3(metallic), 1.0); return; }
    if (debugView == 3) { FragColor = vec4(vec3(roughness), 1.0); return; }
    if (debugView == 4) { FragColor = vec4(rawNormal * 0.5 + 0.5, 1.0); return; }
    if (debugView == 5) { FragColor = vec4(vec3(matAO), 1.0); return; }
    if (debugView == 11) {
        vec2 sdf = texture(sdfShadowAO, TexCoords).rg;
        FragColor = vec4(sdf.r, sdf.r, sdf.r, 1.0); return;
    }
    if (debugView == 12) {
        vec2 sdf = texture(sdfShadowAO, TexCoords).rg;
        FragColor = vec4(sdf.g, sdf.g, sdf.g, 1.0); return;
    }
    // CSM shadow only (isolated from SDF/contact)
    if (debugView == 13) {
        if (length(rawNormal) < 0.1) { FragColor = vec4(1.0); return; }
        float csm = CalculateShadow(FragPos);
        FragColor = vec4(csm, csm, csm, 1.0); return;
    }

    if (length(rawNormal) < 0.1) {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec3 N = normalize(rawNormal);

    // Geometric (smooth) normal reconstructed from position derivatives. Used only
    // by the bump terminator shadowing (Ch 12). Quad-rate accuracy; falls back to
    // the bumped normal when the screen-space quad straddles an object boundary
    // (large position disparity or normals pointing opposite ways).
    vec3 geomN;
    {
        vec3 dPdx = dFdx(FragPos);
        vec3 dPdy = dFdy(FragPos);
        vec3 gn = cross(dPdx, dPdy);
        float gnLen = length(gn);
        float worldDepth = length(FragPos);
        if (gnLen < 1e-5 || (length(dPdx) + length(dPdy)) > 0.5 * max(worldDepth, 1.0)) {
            geomN = N;  // quad spans different surfaces — disable shadowing
        } else {
            geomN = gn / gnLen;
            if (dot(geomN, N) < 0.0) geomN = -geomN;
            if (dot(geomN, N) < 0.3) geomN = N;  // too divergent — likely cross-object
        }
    }
    float bumpAlpha2 = BumpAlpha2(geomN, N);

    // Specular antialiasing (Toksvig 2005): boost effective roughness by per-pixel
    // normal variance. Without this, smooth metallic surfaces produce bright-spot
    // aliasing at distance — the GGX lobe lands on sub-pixel features that the
    // rasterizer doesn't average over. The screen-space derivative of N measures
    // how much the normal varies across a pixel; we convert that to an effective
    // roughness floor.
    vec3 dNdx = dFdx(N);
    vec3 dNdy = dFdy(N);
    float normalVariance = (dot(dNdx, dNdx) + dot(dNdy, dNdy)) * 0.5;
    float varianceRoughness = sqrt(min(2.0 * normalVariance, 1.0));
    roughness = max(roughness, varianceRoughness);

    vec3 V = normalize(viewPos - FragPos);
    float NdotV = max(dot(N, V), 0.001);
    vec3 R = reflect(-V, N);

    // Material F0
    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, metallic);

    // Ambient Fresnel
    vec3 F = FresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kS = F;
    vec3 kD = (1.0 - kS) * (1.0 - metallic);

    // BRDF LUT for ambient specular (split-sum) and multi-scatter
    vec2 brdf = iblEnabled ? texture(brdfLUT, vec2(NdotV, roughness)).rg : vec2(0.0);

    // Multi-scattering BRDF compensation (Kulla-Conty)
    float Ess = brdf.x + brdf.y;
    float Ems = 1.0 - Ess;
    vec3 Favg = F0 + (1.0 - F0) / 21.0;
    vec3 multiScatter = Favg * Favg * Ems / max(1.0 - Favg * (1.0 - Ess), 0.001);

    // Emissive / unlit detection
    vec4 emissiveData = texture(gEmissive, TexCoords);

    // Unlit sprites: gEmissive.a = 1.0 → output albedo directly, skip all lighting
    if (emissiveData.a > 0.5) {
        FragColor = vec4(emissiveData.rgb, 1.0);
        return;
    }

    // SSS strength (normal geometry only)
    float sssAmount = emissiveData.a;

    // ---- Shadows ----
    // Shadow hierarchy: CSM (base) × SDF (soft penumbra) × Contact (fine detail)
    // Each system MULTIPLIES into the result so they complement rather than override.
    // min() was causing SDF quantization artifacts to hard-replace smooth CSM shadows.
    float shadow = CalculateShadow(FragPos);

    float sdfAOVal = 1.0;
    if (sdfShadowsEnabled) {
        vec2 sdfData = texture(sdfShadowAO, TexCoords).rg;
        shadow *= sdfData.r;
        sdfAOVal = sdfData.g;
    }
    if (contactShadowEnabled) {
        // Contact shadows are pixel-precise, safe to use min()
        shadow = min(shadow, texture(contactShadowTex, TexCoords).r);
    }

    // ---- AO ----
    float ao = matAO * sdfAOVal;

    // ---- Direct Lighting ----
    vec3 Lo = vec3(0.0);

    // Directional light
    {
        vec3 L = normalize(-dirLight.direction);
        vec3 radiance = dirLight.color * dirLight.intensity;
        Lo += CalculatePBR(N, V, L, radiance, albedo, metallic, roughness, sssAmount, multiScatter, geomN, bumpAlpha2) * shadow;
    }

    // Point lights
    for (int i = 0; i < numPointLights; i++) {
        vec3 L = normalize(pointLights[i].position - FragPos);
        float distance = length(pointLights[i].position - FragPos);
        float attenuation = pointLights[i].intensity / (distance * distance + 1.0);
        vec3 radiance = pointLights[i].color * attenuation;
        Lo += CalculatePBR(N, V, L, radiance, albedo, metallic, roughness, sssAmount, multiScatter, geomN, bumpAlpha2);
    }

    // Spot lights
    for (int i = 0; i < numSpotLights; i++) {
        vec3 L = normalize(spotLights[i].position - FragPos);
        float distance = length(spotLights[i].position - FragPos);
        float attenuation = spotLights[i].intensity / (distance * distance + 1.0);
        float theta = dot(L, normalize(-spotLights[i].direction));
        float epsilon = max(spotLights[i].cutOff - spotLights[i].outerCutOff, 0.0001);
        float intensity = clamp((theta - spotLights[i].outerCutOff) / epsilon, 0.0, 1.0);
        vec3 radiance = spotLights[i].color * attenuation * intensity;
        Lo += CalculatePBR(N, V, L, radiance, albedo, metallic, roughness, sssAmount, multiScatter, geomN, bumpAlpha2);
    }

    // ---- Specular Occlusion (Lagarde/Frostbite) ----
    // Specular occlusion: only use material AO (baked), NOT SDF AO.
    // SDF AO measures hemisphere occlusion (good for diffuse) but kills specular
    // reflections near objects. The VXGI cone trace in R direction handles
    // directional specular occlusion instead.
    float specOcc = SpecularOcclusion(NdotV, matAO, roughness);

    // ---- IBL (raw lookups — modulated by voxel occlusion below) ----
    vec3 iblIrradiance = vec3(0.0); // raw sky irradiance (before kD/albedo)
    vec3 iblPrefiltered = vec3(0.0); // raw prefiltered env (before BRDF)
    if (iblEnabled) {
        iblIrradiance = texture(irradianceMap, N).rgb;
        const float MAX_REFLECTION_LOD = 4.0;
        iblPrefiltered = textureLod(prefilterMap, R, roughness * MAX_REFLECTION_LOD).rgb;
    }

    if (debugView == 6) { FragColor = vec4(iblPrefiltered * (F * brdf.x + brdf.y), 1.0); return; }
    if (debugView == 7) { FragColor = vec4(iblEnabled ? textureLod(prefilterMap, R, 0.0).rgb : vec3(0.0), 1.0); return; }
    if (debugView == 8) { FragColor = vec4(brdf.x, brdf.y, 0.0, 1.0); return; }
    if (debugView == 9) { FragColor = vec4(F, 1.0); return; }

    // ---- Ambient / Indirect Lighting ----
    vec3 ambient;

    if (vxgiEnabled) {
        // === VXGI is primary GI source. IBL is sky-only fallback. ===

        // Diffuse: wide cones around normal (replaces irradianceMap for local GI)
        vec4 vxgiResult = VoxelConeTraceDiffuse(FragPos, N);
        vec3 vxgiDiffuseRaw = vxgiResult.rgb;
        float voxelAO = vxgiResult.a;
        vec3 indirectDiffuse = kD * vxgiDiffuseRaw * albedo;

        // Sky visibility: trace a cone upward through the voxel grid.
        // If the cone is mostly unoccluded, the surface can see the sky → IBL irradiance applies.
        // Indoor/enclosed surfaces get no sky irradiance (VXGI handles their indirect light).
        float skyVis = 0.0;
        if (iblEnabled) {
            float voxelSize = (voxelGridMax.x - voxelGridMin.x) / float(voxelResolution);
            vec3 skyOrigin = FragPos + vec3(0, 1, 0) * voxelSize * 1.5;
            vec4 skyCone = TraceCone(skyOrigin, vec3(0, 1, 0), 0.577,
                                     length(voxelGridMax - voxelGridMin) * 0.4);
            skyVis = 1.0 - clamp(skyCone.a, 0.0, 1.0);

            // Also modulate by how much the normal faces upward (floors get more sky than walls)
            float normalUpFactor = max(dot(N, vec3(0, 1, 0)), 0.0);
            skyVis *= mix(0.3, 1.0, normalUpFactor); // walls still get some indirect sky
        }

        // IBL diffuse: sky irradiance × sky visibility (only contributes in open-air areas)
        vec3 skyDiffuse = kD * iblIrradiance * albedo * skyVis;

        // Add sky contribution to VXGI diffuse (complementary, not replacing)
        indirectDiffuse += skyDiffuse;

        // Specular: narrow cone along reflection (replaces prefilteredMap for local reflections)
        vec4 specCone = VoxelConeTraceSpecular(FragPos, N, R, roughness);
        float specOccVoxel = clamp(specCone.a, 0.0, 1.0); // occlusion in R direction

        // Apply BRDF integration to VXGI specular
        vec3 vxgiSpec = specCone.rgb * (F * brdf.x + brdf.y + multiScatter) * giSpecularIntensity;

        // IBL specular: pure fallback for when the cone hits nothing (open sky / distant env).
        // Modulated by directional voxel occlusion: if the cone in R direction hit geometry,
        // there's no sky visible in that direction → IBL specular should be zero.
        float specSkyVis = 1.0 - specOccVoxel; // 1 = nothing in R direction, 0 = fully blocked
        vec3 iblSpec = iblPrefiltered * (F * brdf.x + brdf.y + multiScatter) * specSkyVis;

        // SDF-guided boost: when SDF says geometry exists but cone missed it, trust VXGI more
        float vxgiWeight = specOccVoxel;
        if (sdfShadowsEnabled) {
            float probeDistance = length(voxelGridMax - voxelGridMin) * 0.15;
            float sdfHint = SampleGlobalSDF(FragPos + R * probeDistance);
            if (sdfHint < 0.0) {
                vxgiWeight = max(vxgiWeight, 0.7);
                specSkyVis = min(specSkyVis, 0.3); // geometry is there, less sky
            }
        }

        // Reflection cascade: SSR → VXGI specular → IBL sky fallback
        // VXGI contributes proportional to geometry hit, IBL fills the remaining sky
        vec3 nonSSR = vxgiSpec + iblSpec * (1.0 - vxgiWeight);

        vec3 indirectSpec = nonSSR;
        if (ssrEnabled) {
            vec4 ssr = texture(ssrTex, TexCoords);
            // SSR was Fresnel-pre-multiplied at trace time (Ronda 4 M3): the
            // material's F0 chromaticity is already baked into ssr.rgb. We apply
            // the BRDF integration factor (brdf.x + brdf.y + multiScatter) but
            // not F again — that would double-count Fresnel.
            vec3 ssrSpec = ssr.rgb * (brdf.x + brdf.y + multiScatter);
            float fresnelLum = max(F.r, max(F.g, F.b));
            float ssrBlend = ssr.a * fresnelLum;
            indirectSpec = mix(nonSSR, ssrSpec, ssrBlend);
        }

        // Specular occlusion (geometric)
        indirectSpec *= specOcc;

        // SSS from GI
        vec3 sssGI = vec3(0.0);
        if (sssAmount > 0.0) {
            vec3 backLight = VoxelConeTraceDiffuse(FragPos, -N).rgb;
            sssGI = backLight * sssTintColor * albedo * sssAmount * giDiffuseIntensity;
        }

        // Fallback ambient for metals when IBL is not loaded
        vec3 fallbackAmbient = iblEnabled ? vec3(0.0) : ambientColor * F;

        // AO: material AO is baked and reliable. SDF AO and voxel AO are
        // complementary but stacking all three multiplicatively over-darkens
        // curved geometry (spheres). Use max of runtime AOs to avoid triple-darken.
        float runtimeAO = min(sdfAOVal, mix(1.0, voxelAO, 0.3));
        float combinedAO = matAO * runtimeAO;

        ambient = (indirectDiffuse * giDiffuseIntensity + indirectSpec + sssGI + fallbackAmbient) * combinedAO;

    } else if (iblEnabled) {
        // IBL only — static environment lighting (no VXGI available)
        vec3 iblDiffuse = kD * iblIrradiance * albedo;
        vec3 iblSpecular = iblPrefiltered * (F * brdf.x + brdf.y + multiScatter);
        vec3 specContrib = iblSpecular * specOcc;
        if (ssrEnabled) {
            vec4 ssr = texture(ssrTex, TexCoords);
            // F already pre-multiplied into ssr.rgb (Ronda 4 M3).
            vec3 ssrSpec = ssr.rgb * (brdf.x + brdf.y + multiScatter);
            float fresnelLum = max(F.r, max(F.g, F.b));
            float ssrBlend = ssr.a * fresnelLum;
            specContrib = mix(iblSpecular * specOcc, ssrSpec * specOcc, ssrBlend);
        }
        ambient = (iblDiffuse + specContrib) * ao;

    } else {
        // Flat ambient fallback
        ambient = ambientColor * albedo * ao;
    }

    // ---- Rim Lighting ----
    vec3 rim = vec3(0.0);
    if (rimEnabled) {
        float rimNdotV = max(dot(N, V), 0.0);
        float rimFactor = 1.0 - rimNdotV;
        rimFactor = pow(rimFactor, rimPower);
        float backlight = max(dot(N, normalize(dirLight.direction)), 0.0);
        rimFactor *= mix(0.3, 1.0, backlight);
        if (celBands >= 2) {
            rimFactor = StylizedRamp(rimFactor);
        }
        rim = rimColor * rimFactor * rimIntensity;
    }

    vec3 emissive = emissiveData.rgb;

    // When temporal GI is enabled, blend current frame's indirect with previous filtered result
    vec3 finalAmbient = ambient;
    if (giTemporalEnabled && vxgiEnabled) {
        vec3 prevGI = texture(giFilteredPrev, TexCoords).rgb;
        // Soft blend: 80% current cone trace + 20% temporally filtered history
        // The heavy lifting (clamping, reprojection) is done in the gi_temporal.comp pass
        finalAmbient = mix(ambient, prevGI, 0.2);
    }

    // VXGI light injection applies CSM shadow to voxel radiance, but at 128³
    // the voxel shadow boundary is much blurrier than CSM at 2048². This lets
    // indirect light leak into sharp CSM shadow regions.
    // Scale the correction by directional light intensity: strong sun = strong
    // indirect = more leak to correct. At night (low intensity) almost no correction.
    float leakStrength = clamp(dirLight.intensity / 2.5, 0.0, 1.0); // 0 at night, 1 at noon
    float ambientShadowFactor = mix(1.0, shadow, 0.25 * leakStrength);
    // Component debug views — isolate each contribution to find artifacts
    if (debugView == 14) { FragColor = vec4(Lo, 1.0); return; }                        // Direct light only (includes shadow)
    if (debugView == 15) { FragColor = vec4(finalAmbient, 1.0); return; }               // Indirect/ambient only (VXGI+IBL)
    if (debugView == 16) { FragColor = vec4(vec3(shadow), 1.0); return; }               // Combined shadow (CSM*SDF*contact)
    if (debugView == 17) {                                                               // Direct light WITHOUT shadow
        vec3 L = normalize(-dirLight.direction);
        vec3 rad = dirLight.color * dirLight.intensity;
        vec3 unshadowed = CalculatePBR(N, V, L, rad, albedo, metallic, roughness, sssAmount, multiScatter, geomN, bumpAlpha2);
        FragColor = vec4(unshadowed, 1.0); return;
    }
    if (debugView == 18) {                                                               // Point lights only
        vec3 plOnly = vec3(0.0);
        for (int i = 0; i < numPointLights; i++) {
            vec3 L = normalize(pointLights[i].position - FragPos);
            float dist = length(pointLights[i].position - FragPos);
            float att = pointLights[i].intensity / (dist * dist + 1.0);
            plOnly += CalculatePBR(N, V, L, pointLights[i].color * att, albedo, metallic, roughness, sssAmount, multiScatter, geomN, bumpAlpha2);
        }
        FragColor = vec4(plOnly, 1.0); return;
    }

    vec3 color = finalAmbient * ambientShadowFactor + Lo + rim + emissive;
    FragColor = vec4(color, 1.0);
}
