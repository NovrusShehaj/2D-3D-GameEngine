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
    float nv = max(dot(n, v), 0);
    vec3 F = fresnel(nv, f0);
    vec3 diffuse = texture(irradiance, n).rgb * albedo * (1 - m) * (1 - F);
    vec2 br = texture(brdf, vec2(nv, r)).rg;
    vec3 spec = textureLod(prefiltered, reflect(-v, n), r * 5).rgb * (F * br.x + br.y);
    float ao = hasTex[3] != 0 ? mix(1, texture(tex3, uv(3)).r, occlusionStrength) : 1;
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
uniform float threshold, exposure, bloomStrength, saturation;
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
} // namespace Engine::Render3D::Shaders
