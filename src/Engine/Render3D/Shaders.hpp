#pragma once
namespace Engine::Render3D::Shaders {
inline constexpr const char *DebugVertex = R"GLSL(#version 330 core
layout(location=0)in vec3 position;layout(location=1)in vec3 color;uniform mat4 vp;out vec3 Color;void main(){Color=color;gl_Position=vp*vec4(position,1);})GLSL";
inline constexpr const char *DebugFragment = R"GLSL(#version 330 core
in vec3 Color;out vec4 FragColor;void main(){FragColor=vec4(Color,1);})GLSL";

inline constexpr const char *Mesh = R"GLSL(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv0;
layout(location = 3) in vec2 uv1;
layout(location = 4) in vec4 color;
layout(location = 5) in mat4 model;
layout(location=9)in uvec4 joints;layout(location=10)in vec4 weights;layout(location=11)in int skinOffset;
uniform samplerBuffer jointPalette;
mat4 joint(uint j){int offset=(skinOffset+int(j))*4;return mat4(texelFetch(jointPalette,offset),texelFetch(jointPalette,offset+1),texelFetch(jointPalette,offset+2),texelFetch(jointPalette,offset+3));}
uniform mat4 vp, view;
out vec3 worldPos, N;
out vec2 UV0, UV1;
out vec4 Color;
out float viewDepth;
void main() {
    mat4 skin = mat4(1);
    if (skinOffset >= 0 && dot(weights, vec4(1)) > 0) {
        skin = mat4(0);
        if (weights.x > 0) skin += weights.x * joint(joints.x);
        if (weights.y > 0) skin += weights.y * joint(joints.y);
        if (weights.z > 0) skin += weights.z * joint(joints.z);
        if (weights.w > 0) skin += weights.w * joint(joints.w);
    }
    mat4 transform=model*skin;
    vec4 p = transform * vec4(position, 1);
    worldPos = p.xyz;
    N = transpose(inverse(mat3(transform))) * normal;
    UV0 = uv0;
    UV1 = uv1;
    Color = color;
    viewDepth = -(view * p).z;
    gl_Position = vp * p;
}
)GLSL";
inline constexpr const char *PBR = R"GLSL(#version 330 core
in vec3 worldPos, N;
in float viewDepth;
out vec4 FragColor;

uniform sampler2D tex0, tex1, tex2, tex3, tex4;
uniform int hasTex[5], coord[5];
uniform vec4 uvTransform[5];
uniform float uvRotation[5];
in vec2 UV0, UV1;
in vec4 Color;
vec2 uv(int i) {
    vec2 p = (coord[i] == 0 ? UV0 : UV1) * uvTransform[i].xy;
    float c = cos(uvRotation[i]), s = sin(uvRotation[i]);
    return mat2(c, s, -s, c) * p + uvTransform[i].zw;
}
uniform vec4 baseColor;
uniform float alphaCutoff;
uniform int alphaMode;
vec4 base() {
    vec4 b = baseColor * Color;
    if (hasTex[0] != 0)
        b *= texture(tex0, uv(0));
    if (alphaMode == 1 && b.a < alphaCutoff)
        discard;
    return b;
}

uniform vec3 eye, emissive;
uniform float metallic, roughness, normalScale, occlusionStrength;
uniform int unlit;
uniform vec3 sunDirection, sunColor;
uniform vec3 pointPosition[8], pointColor[8];
uniform float pointRange[8];
uniform int pointCount;
uniform vec3 spotPosition[4], spotDirection[4], spotColor[4];
uniform vec4 spotParams[4];
uniform int spotCount, spotShadows[4];
uniform sampler2DArray dirDepth, spotDepth;
uniform mat4 cascadeVP[3], spotVP[4];
uniform vec3 cascadeFar;
uniform int shadows;
uniform float bias, slopeBias, ambient;
uniform samplerCube irradiance, prefiltered;
uniform sampler2D brdf;
// P24: clustered lights, screen-space AO, reflection probes, wet surfaces.
uniform int clustered, clusterCount, ssao, probeCount;
uniform samplerBuffer lightData;
uniform usamplerBuffer clusterData;
uniform ivec3 clusterDims;
uniform vec2 clusterDepth, viewportSize;
uniform sampler2D aoTex;
uniform vec3 probeMin[2], probeMax[2], probeCenter[2];
uniform samplerCube probe0, probe1;
uniform float wetness;
const float PI = 3.14159265359;
float shadowMap(sampler2DArray map, mat4 vp, int layer, vec3 n, vec3 l) {
    vec4 q = vp * vec4(worldPos, 1);
    if (q.w <= 0)
        return 1.0;
    vec3 p = q.xyz / q.w * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0))) || any(greaterThan(p, vec3(1))))
        return 1.0;
    float b = max(bias, slopeBias * (1 - dot(n, l)));
    vec2 texel = 1.0 / vec2(textureSize(map, 0).xy);
    vec3 dx = dFdx(p), dy = dFdy(p);
    float determinant = dx.x * dy.y - dx.y * dy.x;
    vec2 gradient = abs(determinant) > 1e-8
                        ? vec2(dx.z * dy.y - dy.z * dx.y, dx.x * dy.z - dy.x * dx.z) / determinant
                        : vec2(0);
    b += dot(abs(gradient), texel) * 0.5;
    float lit = 0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            float d = texture(map, vec3(p.xy + vec2(x, y) * texel, layer)).r;
            lit += p.z + dot(gradient, vec2(x, y) * texel) - b <= d ? 1.0 : 0.0;
        }
    return lit / 9;
}
vec3 fresnel(float v, vec3 f) { return f + (1 - f) * pow(clamp(1 - v, 0, 1), 5); }
vec3 direct(vec3 n, vec3 v, vec3 l, vec3 radiance, vec3 albedo, float metal, float rough, vec3 f0) {
    if(dot(n,l)<=0.0)return vec3(0.0);
    vec3 h = normalize(v + l);
    float nv = max(dot(n, v), 0.001), nl = max(dot(n, l), 0), nh = max(dot(n, h), 0),
          hv = max(dot(h, v), 0);
    float a = rough * rough, a2 = a * a, d = nh * nh * (a2 - 1) + 1;
    float D = a2 / max(PI * d * d, 0.00001);
    float k = (rough + 1) * (rough + 1) / 8;
    float G = nv / (nv * (1 - k) + k) * nl / (nl * (1 - k) + k);
    vec3 F = fresnel(hv, f0);
    return ((1 - F) * (1 - metal) * albedo / PI + D * G * F / max(4 * nv * nl, 0.001)) * radiance *
           nl;
}
vec3 clusterLight(int index, vec3 n, vec3 v, vec3 albedo, float m, float r, vec3 f0) {
    vec4 a = texelFetch(lightData, index * 4), c = texelFetch(lightData, index * 4 + 1),
         d = texelFetch(lightData, index * 4 + 2), e = texelFetch(lightData, index * 4 + 3);
    vec3 delta = a.xyz - worldPos;
    float dist = length(delta);
    vec3 l = delta / max(dist, 0.001);
    float attenuation = pow(clamp(1 - pow(dist / a.w, 4), 0, 1), 2) / max(dist * dist, 0.01);
    vec3 radiance = c.rgb * attenuation;
    if (c.a > 0.5)
        radiance *= smoothstep(e.x, d.w, dot(-l, d.xyz));
    return direct(n, v, l, radiance, albedo, m, r, f0);
}
vec3 probeSample(int i, vec3 dir, float lod) {
    return i == 0 ? textureLod(probe0, dir, lod).rgb : textureLod(probe1, dir, lod).rgb;
}
void main() {
    vec4 b = base();
    vec3 albedo = b.rgb;
    vec3 n = normalize(N);
    if (!gl_FrontFacing)
        n = -n;
    if (hasTex[2] != 0) {
        vec3 t = texture(tex2, uv(2)).xyz * 2 - 1;
        t.xy *= normalScale;
        vec3 dp1 = dFdx(worldPos), dp2 = dFdy(worldPos);
        vec2 du1 = dFdx(uv(2)), du2 = dFdy(uv(2));
        vec3 T = dp1 * du2.y - dp2 * du1.y, B = -dp1 * du2.x + dp2 * du1.x;
        float inv = inversesqrt(max(max(dot(T, T), dot(B, B)), 0.000001));
        n = normalize(mat3(T * inv, B * inv, n) * t);
    }
    float m = metallic, r = roughness;
    if (hasTex[1] != 0) {
        vec4 mr = texture(tex1, uv(1));
        m *= mr.b;
        r *= mr.g;
    }
    m = clamp(m, 0, 1);
    r = clamp(r, 0.045, 1);
    float wet = wetness * smoothstep(0.35, 0.85, n.y);
    albedo *= mix(1.0, 0.55, wet);
    r = mix(r, 0.08, wet * 0.85);
    vec3 emission = emissive;
    if (hasTex[4] != 0)
        emission *= texture(tex4, uv(4)).rgb;
    if (unlit != 0) {
        FragColor = vec4(albedo + emission, b.a);
        return;
    }
    vec3 v = normalize(eye - worldPos), f0 = mix(vec3(0.04), albedo, m);
    vec3 l = normalize(-sunDirection);
    int cascade = viewDepth < cascadeFar.x ? 0 : (viewDepth < cascadeFar.y ? 1 : 2);
    float visibility = shadows != 0 ? shadowMap(dirDepth, cascadeVP[cascade], cascade, n, l) : 1;
    vec3 result = direct(n, v, l, sunColor, albedo, m, r, f0) * visibility;
    for (int i = 0; i < 8; i++) {
        if (i >= pointCount)
            break;
        vec3 delta = pointPosition[i] - worldPos;
        float d = length(delta);
        float attenuation = pow(clamp(1 - pow(d / pointRange[i], 4), 0, 1), 2) / max(d * d, 0.01);
        result +=
            direct(n, v, delta / max(d, 0.001), pointColor[i] * attenuation, albedo, m, r, f0);
    }
    for (int i = 0; i < 4; i++) {
        if (i >= spotCount)
            break;
        vec3 delta = spotPosition[i] - worldPos;
        float d = length(delta);
        vec3 sl = delta / max(d, 0.001);
        float cone =
            smoothstep(spotParams[i].y, spotParams[i].x, dot(-sl, normalize(spotDirection[i])));
        float attenuation = pow(clamp(1 - pow(d / spotParams[i].z, 4), 0, 1), 2) / max(d * d, 0.01);
        float sh =
            shadows != 0 && spotShadows[i] != 0 ? shadowMap(spotDepth, spotVP[i], i, n, sl) : 1;
        result += direct(n, v, sl, spotColor[i] * attenuation * cone * sh, albedo, m, r, f0);
    }
    if (clustered != 0) {
        ivec2 tile = clamp(ivec2(gl_FragCoord.xy / viewportSize * vec2(clusterDims.xy)), ivec2(0),
                           clusterDims.xy - 1);
        int slice = clamp(int(floor(log(max(viewDepth, 1e-4)) * clusterDepth.x + clusterDepth.y)),
                          0, clusterDims.z - 1);
        int cluster = (slice * clusterDims.y + tile.y) * clusterDims.x + tile.x;
        uint header = texelFetch(clusterData, cluster).r;
        int offset = int(header >> 8u), count = int(header & 255u);
        for (int i = 0; i < count; i++)
            result += clusterLight(int(texelFetch(clusterData, clusterCount + offset + i).r), n, v,
                                   albedo, m, r, f0);
    }
    float nv = max(dot(n, v), 0);
    vec3 F = fresnel(nv, f0);
    vec3 R = reflect(-v, n);
    vec3 envDiffuse = texture(irradiance, n).rgb, envSpecular = textureLod(prefiltered, R, r * 5).rgb;
    for (int i = 0; i < 2; i++) {
        if (i >= probeCount)
            break;
        vec3 lo = probeMin[i], hi = probeMax[i];
        vec3 inside = min(worldPos - lo, hi - worldPos);
        float weight = clamp(min(min(inside.x, inside.y), inside.z) / 1.0, 0, 1);
        if (weight <= 0)
            continue;
        vec3 far = max((hi - worldPos) / R, (lo - worldPos) / R);
        float t = min(min(far.x, far.y), far.z);
        vec3 dir = worldPos + R * t - probeCenter[i];
        envSpecular = mix(envSpecular, probeSample(i, dir, r * 5), weight);
        envDiffuse = mix(envDiffuse, probeSample(i, n, 5.0), weight);
    }
    vec3 diffuse = envDiffuse * albedo * (1 - m) * (1 - F);
    vec2 br = texture(brdf, vec2(nv, r)).rg;
    vec3 spec = envSpecular * (F * br.x + br.y);
    float ao = hasTex[3] != 0 ? mix(1, texture(tex3, uv(3)).r, occlusionStrength) : 1;
    if (ssao != 0)
        ao *= texture(aoTex, gl_FragCoord.xy / viewportSize).r;
    FragColor = vec4(result + (diffuse + spec) * ambient * ao + emission, alphaMode == 2 ? b.a : 1);
}
)GLSL";
inline constexpr const char *Shadow = R"GLSL(#version 330 core

uniform sampler2D tex0, tex1, tex2, tex3, tex4;
uniform int hasTex[5], coord[5];
uniform vec4 uvTransform[5];
uniform float uvRotation[5];
in vec2 UV0, UV1;
in vec4 Color;
vec2 uv(int i) {
    vec2 p = (coord[i] == 0 ? UV0 : UV1) * uvTransform[i].xy;
    float c = cos(uvRotation[i]), s = sin(uvRotation[i]);
    return mat2(c, s, -s, c) * p + uvTransform[i].zw;
}
uniform vec4 baseColor;
uniform float alphaCutoff;
uniform int alphaMode;
vec4 base() {
    vec4 b = baseColor * Color;
    if (hasTex[0] != 0)
        b *= texture(tex0, uv(0));
    if (alphaMode == 1 && b.a < alphaCutoff)
        discard;
    return b;
}
void main() { base(); })GLSL";
inline constexpr const char *Fullscreen = R"GLSL(#version 330 core
out vec2 UV;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    UV = p;
    gl_Position = vec4(p * 2 - 1, 0, 1);
}
)GLSL";
inline constexpr const char *Post = R"GLSL(#version 330 core
in vec2 UV;
out vec4 FragColor;
uniform sampler2D source, bloomTex;
uniform int mode;
uniform vec2 direction;
uniform float threshold, exposure, bloomStrength, saturation, rain, time;
uniform vec3 lift, gamma, gain;
vec3 linearToSRGB(vec3 x) {
    return mix(12.92 * x, 1.055 * pow(max(x, vec3(0)), vec3(1.0 / 2.4)) - 0.055,
               step(vec3(0.0031308), x));
}
float luma(vec3 x) { return dot(x, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec3 c = texture(source, UV).rgb;
    if (mode == 0) {
        float b = max(max(c.r, c.g), c.b);
        c *= max(b - threshold, 0) / max(b, 0.0001);
    }
    if (mode == 1) {
        vec2 texel = direction / vec2(textureSize(source, 0));
        c *= 0.227027;
        float w[4] = float[](0.1945946, 0.1216216, 0.054054, 0.016216);
        for (int i = 1; i <= 4; i++)
            c += (texture(source, UV + texel * i).rgb + texture(source, UV - texel * i).rgb) *
                 w[i - 1];
    }
    if (mode == 2) {
        c = (c + (bloomStrength > 0 ? texture(bloomTex, UV).rgb * bloomStrength : vec3(0))) *
            exposure;
        c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0, 1);
        c = pow(max(c + lift, vec3(0)), 1.0 / gamma) * gain;
        c = mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, saturation);
        if (rain > 0) {
            vec2 g = vec2(UV.x * 160.0, UV.y * 6.0 + time * 9.0);
            float h = fract(sin(floor(g.x) * 12.9898) * 43758.5453);
            float y = fract(g.y + h * 7.0);
            float streak = smoothstep(0.0, 0.03, y) * (1.0 - smoothstep(0.03, 0.12, y)) *
                           step(0.55, h) * (1.0 - abs(fract(g.x) - 0.5) * 2.0);
            c = mix(c, vec3(0.75, 0.8, 0.85), clamp(streak * rain * 0.35, 0, 1));
        }
        c = linearToSRGB(clamp(c, 0, 1));
    }
    if (mode == 3) {
        vec2 t = 1.0 / vec2(textureSize(source, 0));
        vec3 nw = texture(source, UV + vec2(-1, 1) * t).rgb,
             ne = texture(source, UV + vec2(1, 1) * t).rgb,
             sw = texture(source, UV + vec2(-1, -1) * t).rgb,
             se = texture(source, UV + vec2(1, -1) * t).rgb;
        float m = luma(c), a = luma(nw), b = luma(ne), d = luma(sw), e = luma(se);
        float low = min(m, min(min(a, b), min(d, e))), high = max(m, max(max(a, b), max(d, e)));
        if (high - low > max(0.0312, high * 0.125)) {
            vec2 dir = vec2(-((a + b) - (d + e)), ((a + d) - (b + e)));
            float reduce = max((a + b + d + e) * 0.03125, 1.0 / 128);
            dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), vec2(-8), vec2(8)) * t;
            vec3 aa = 0.5 * (texture(source, UV + dir * (1.0 / 3 - 0.5)).rgb +
                             texture(source, UV + dir * (2.0 / 3 - 0.5)).rgb);
            vec3 bb = aa * 0.5 + 0.25 * (texture(source, UV - dir * 0.5).rgb +
                                         texture(source, UV + dir * 0.5).rgb);
            float lb = luma(bb);
            c = lb < low || lb > high ? aa : bb;
        }
    }
    if (mode == 4) {
        FragColor = vec4(c, 1);
        return;
    }
    FragColor = vec4(c, 1);
}
)GLSL";
inline constexpr const char *IBL = R"GLSL(#version 330 core
in vec2 UV;
out vec4 FragColor;
uniform samplerCube environment;
uniform int face, mode;
uniform float roughness;
const float PI = 3.14159265359;
vec3 direction(vec2 p) {
    if (face == 0)
        return normalize(vec3(1, -p.y, -p.x));
    if (face == 1)
        return normalize(vec3(-1, -p.y, p.x));
    if (face == 2)
        return normalize(vec3(p.x, 1, p.y));
    if (face == 3)
        return normalize(vec3(p.x, -1, -p.y));
    if (face == 4)
        return normalize(vec3(p.x, -p.y, 1));
    return normalize(vec3(-p.x, -p.y, -1));
}
float radical(uint bits) {
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}
vec3 sampleGGX(vec2 xi, vec3 n) {
    float r = mode == 2 ? UV.y : roughness;
    float a = r * r, phi = 2 * PI * xi.x, ct = sqrt((1 - xi.y) / (1 + (a * a - 1) * xi.y)),
          st = sqrt(max(1 - ct * ct, 0));
    vec3 h = vec3(cos(phi) * st, sin(phi) * st, ct);
    vec3 up = abs(n.z) < 0.999 ? vec3(0, 0, 1) : vec3(1, 0, 0);
    vec3 t = normalize(cross(up, n));
    return normalize(t * h.x + cross(n, t) * h.y + n * h.z);
}
void main() {
    vec3 n = direction(UV * 2 - 1);
    vec3 total = vec3(0);
    float weight = 0;
    if (mode == 2) {
        float nv = max(UV.x, 0.001);
        vec3 v = vec3(sqrt(max(1 - nv * nv, 0)), 0, nv);
        float A = 0, B = 0;
        for (uint i = 0u; i < 128u; i++) {
            vec3 h = sampleGGX(vec2(float(i) / 128, radical(i)), vec3(0, 0, 1)),
                 l = normalize(2 * dot(v, h) * h - v);
            float nl = max(l.z, 0), nh = max(h.z, 0), vh = max(dot(v, h), 0);
            if (nl > 0) {
                float k = UV.y * UV.y / 2;
                float G = nv / (nv * (1 - k) + k) * nl / (nl * (1 - k) + k);
                float vis = G * vh / max(nh * nv, 0.001), fc = pow(1 - vh, 5);
                A += (1 - fc) * vis;
                B += fc * vis;
            }
        }
        FragColor = vec4(A / 128, B / 128, 0, 1);
        return;
    }
    vec3 up = abs(n.y) < 0.999 ? vec3(0, 1, 0) : vec3(0, 0, 1), t = normalize(cross(up, n)),
         b = cross(n, t);
    for (uint i = 0u; i < 128u; i++) {
        vec2 xi = vec2(float(i) / 128, radical(i));
        vec3 l;
        if (mode == 0) {
            float phi = 2 * PI * xi.x, r = sqrt(xi.y);
            l = normalize(t * (cos(phi) * r) + b * (sin(phi) * r) + n * sqrt(1 - xi.y));
            total += textureLod(environment, l, 0).rgb;
            weight += 1;
        } else {
            vec3 h = sampleGGX(xi, n);
            l = normalize(2 * dot(n, h) * h - n);
            float nl = max(dot(n, l), 0);
            if (nl > 0) {
                total += textureLod(environment, l, roughness * 3).rgb * nl;
                weight += nl;
            }
        }
    }
    FragColor = vec4(total / max(weight, 0.001), 1);
}
)GLSL";
inline constexpr const char *Sky = R"GLSL(#version 330 core
in vec2 UV;
out vec4 FragColor;
uniform mat4 inverseVP;
uniform vec3 eye;
uniform samplerCube environment;
void main() {
    vec4 p = inverseVP * vec4(UV * 2 - 1, 1, 1);
    FragColor = vec4(textureLod(environment, normalize(p.xyz / p.w - eye), 0).rgb, 1);
}
)GLSL";
// P24 depth/normal prepass: octahedral view-space normal, roughness, metallic.
inline constexpr const char *Prepass = R"GLSL(#version 330 core
in vec3 worldPos, N;
in float viewDepth;
out vec4 FragColor;
uniform sampler2D tex0, tex1, tex2, tex3, tex4;
uniform int hasTex[5], coord[5];
uniform vec4 uvTransform[5];
uniform float uvRotation[5];
in vec2 UV0, UV1;
in vec4 Color;
vec2 uv(int i) {
    vec2 p = (coord[i] == 0 ? UV0 : UV1) * uvTransform[i].xy;
    float c = cos(uvRotation[i]), s = sin(uvRotation[i]);
    return mat2(c, s, -s, c) * p + uvTransform[i].zw;
}
uniform vec4 baseColor;
uniform float alphaCutoff, metallic, roughness, wetness;
uniform int alphaMode;
uniform mat4 view;
vec2 octEncode(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    vec2 e = n.z >= 0 ? n.xy : (1.0 - abs(n.yx)) * vec2(n.x >= 0 ? 1 : -1, n.y >= 0 ? 1 : -1);
    return e;
}
void main() {
    vec4 b = baseColor * Color;
    if (hasTex[0] != 0)
        b *= texture(tex0, uv(0));
    if (alphaMode == 1 && b.a < alphaCutoff)
        discard;
    vec3 n = normalize(N);
    if (!gl_FrontFacing)
        n = -n;
    float m = metallic, r = roughness;
    if (hasTex[1] != 0) {
        vec4 mr = texture(tex1, uv(1));
        m *= mr.b;
        r *= mr.g;
    }
    r = clamp(r, 0.045, 1);
    r = mix(r, 0.08, wetness * smoothstep(0.35, 0.85, n.y) * 0.85);
    FragColor = vec4(octEncode(normalize(mat3(view) * n)), r, clamp(m, 0, 1));
}
)GLSL";
inline constexpr const char *ScreenSpaceCommon = R"GLSL(
uniform sampler2D depthTex, normalTex;
uniform mat4 projection, inverseProjection;
vec3 octDecode(vec2 e) {
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0)
        n.xy = (1.0 - abs(n.yx)) * vec2(n.x >= 0 ? 1 : -1, n.y >= 0 ? 1 : -1);
    return normalize(n);
}
vec3 viewPosition(vec2 uv) {
    float d = texture(depthTex, uv).r;
    vec4 p = inverseProjection * vec4(uv * 2 - 1, d * 2 - 1, 1);
    return p.xyz / p.w;
}
float hash(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
)GLSL";
inline constexpr const char *SSAO = R"GLSL(
in vec2 UV;
out vec4 FragColor;
uniform int mode;
uniform float radius, intensity;
uniform sampler2D source;
const vec3 kernel[16] = vec3[](
    vec3(0.054, -0.042, 0.035), vec3(-0.089, 0.023, 0.061), vec3(0.021, 0.118, 0.052),
    vec3(-0.032, -0.107, 0.119), vec3(0.183, 0.045, 0.087), vec3(-0.161, -0.122, 0.064),
    vec3(0.041, -0.215, 0.152), vec3(-0.028, 0.257, 0.121), vec3(0.301, -0.118, 0.163),
    vec3(-0.287, 0.141, 0.229), vec3(0.102, 0.365, 0.198), vec3(-0.213, -0.329, 0.271),
    vec3(0.452, 0.152, 0.301), vec3(-0.402, -0.281, 0.331), vec3(0.181, -0.512, 0.402),
    vec3(-0.091, 0.587, 0.462));
void main() {
    if (mode == 1) {
        vec2 texel = 1.0 / vec2(textureSize(source, 0));
        float sum = 0;
        for (int y = -2; y <= 1; y++)
            for (int x = -2; x <= 1; x++)
                sum += texture(source, UV + (vec2(x, y) + 0.5) * texel).r;
        FragColor = vec4(vec3(sum / 16.0), 1);
        return;
    }
    if (texture(depthTex, UV).r >= 1.0) {
        FragColor = vec4(1);
        return;
    }
    vec3 p = viewPosition(UV), n = octDecode(texture(normalTex, UV).xy);
    float angle = hash(gl_FragCoord.xy) * 6.2831853;
    vec3 t = normalize(cross(n, abs(n.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 b = cross(n, t);
    vec3 rt = t * cos(angle) + b * sin(angle), rb = cross(n, rt);
    float occlusion = 0;
    for (int i = 0; i < 16; i++) {
        vec3 k = kernel[i];
        vec3 s = p + (rt * k.x + rb * k.y + n * k.z) * radius;
        vec4 q = projection * vec4(s, 1);
        vec2 suv = q.xy / q.w * 0.5 + 0.5;
        if (any(lessThan(suv, vec2(0))) || any(greaterThan(suv, vec2(1))))
            continue;
        float sceneZ = viewPosition(suv).z;
        float range = smoothstep(0.0, 1.0, radius / max(abs(p.z - sceneZ), 1e-4));
        occlusion += (sceneZ >= s.z + 0.025 ? 1.0 : 0.0) * range;
    }
    FragColor = vec4(vec3(clamp(1.0 - occlusion / 16.0 * intensity, 0, 1)), 1);
}
)GLSL";
inline constexpr const char *SSR = R"GLSL(
in vec2 UV;
out vec4 FragColor;
uniform sampler2D colorTex;
uniform float maxDistance, intensity, maxRoughness;
uniform int steps;
void main() {
    FragColor = vec4(0);
    if (texture(depthTex, UV).r >= 1.0)
        return;
    vec4 g = texture(normalTex, UV);
    float rough = g.z;
    if (rough > maxRoughness)
        return;
    vec3 p = viewPosition(UV), n = octDecode(g.xy), v = normalize(p);
    vec3 r = normalize(reflect(v, n));
    float stepLength = maxDistance / float(steps);
    vec3 previous = p + n * 0.02;
    vec2 hitUV = vec2(-1);
    float travelled = 0;
    for (int i = 1; i <= 64; i++) {
        if (i > steps)
            break;
        vec3 s = p + n * 0.02 + r * (stepLength * float(i));
        vec4 q = projection * vec4(s, 1);
        if (q.w <= 0.01)
            break;
        vec2 uv = q.xy / q.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1))))
            break;
        float diff = viewPosition(uv).z - s.z;
        if (diff > 0 && diff < stepLength * 2.0 + 0.3) {
            vec3 a = previous, b = s;
            for (int k = 0; k < 6; k++) {
                vec3 m = (a + b) * 0.5;
                vec4 mq = projection * vec4(m, 1);
                vec2 muv = mq.xy / mq.w * 0.5 + 0.5;
                if (viewPosition(muv).z - m.z > 0)
                    b = m;
                else
                    a = m;
            }
            vec4 hq = projection * vec4(b, 1);
            hitUV = hq.xy / hq.w * 0.5 + 0.5;
            travelled = length(b - p);
            break;
        }
        previous = s;
    }
    if (hitUV.x < 0)
        return;
    float edge = smoothstep(0.0, 0.08, min(min(hitUV.x, 1 - hitUV.x), min(hitUV.y, 1 - hitUV.y)));
    float f0 = mix(0.04, 0.9, g.w);
    float fresnel = f0 + (1 - f0) * pow(1 - max(dot(-v, n), 0), 5);
    float w = intensity * edge * (1 - rough / maxRoughness) * fresnel *
              (1 - clamp(travelled / maxDistance, 0, 1));
    FragColor = vec4(texture(colorTex, hitUV).rgb * w, w);
}
)GLSL";
inline constexpr const char *Fog = R"GLSL(#version 330 core
in vec2 UV;
out vec4 FragColor;
uniform sampler2D colorTex, depthTex;
uniform sampler2DArray dirDepth;
uniform mat4 inverseVP, cascadeVP[3];
uniform vec3 cascadeFar, eye, forward, sunDirection, sunColor, fogColor;
uniform float density, falloff, baseHeight, anisotropy, sunScattering, maxDistance, ambient;
uniform int steps, shadows, mode;
uniform sampler2D fogTex;
float sunVisibility(vec3 p, float depth) {
    if (shadows == 0)
        return 1.0;
    int c = depth < cascadeFar.x ? 0 : (depth < cascadeFar.y ? 1 : 2);
    vec4 q = cascadeVP[c] * vec4(p, 1);
    vec3 s = q.xyz / q.w * 0.5 + 0.5;
    if (any(lessThan(s, vec3(0))) || any(greaterThan(s, vec3(1))))
        return 1.0;
    return s.z - 0.002 <= texture(dirDepth, vec3(s.xy, c)).r ? 1.0 : 0.0;
}
void main() {
    vec3 c = texture(colorTex, UV).rgb;
    if (mode == 1) { // full-resolution composite of the half-resolution march
        vec4 f = texture(fogTex, UV);
        FragColor = vec4(c * f.a + f.rgb, 1);
        return;
    }
    float d = texture(depthTex, UV).r;
    vec4 w = inverseVP * vec4(UV * 2 - 1, d * 2 - 1, 1);
    vec3 ray = w.xyz / w.w - eye;
    float dist = length(ray);
    vec3 dir = ray / max(dist, 1e-4);
    dist = d >= 1.0 ? maxDistance : min(dist, maxDistance);
    float stepLength = dist / float(steps);
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float g = anisotropy, cosine = dot(dir, -normalize(sunDirection));
    float phase = (1 - g * g) / (12.5663706 * pow(max(1 + g * g - 2 * g * cosine, 1e-4), 1.5));
    float transmittance = 1;
    vec3 scattered = vec3(0);
    for (int i = 0; i < 128; i++) {
        if (i >= steps)
            break;
        float t = (float(i) + jitter) * stepLength;
        vec3 p = eye + dir * t;
        float rho = density * exp(-falloff * max(p.y - baseHeight, 0.0));
        vec3 light = sunColor * (sunVisibility(p, t * dot(dir, forward)) * phase * sunScattering) +
                     fogColor * ambient;
        scattered += transmittance * light * rho * stepLength;
        transmittance *= exp(-rho * stepLength);
    }
    FragColor = vec4(scattered, transmittance);
}
)GLSL";
} // namespace Engine::Render3D::Shaders
