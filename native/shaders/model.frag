#version 450
// glTF metallic-roughness under a small procedural studio. No environment files needed.
layout(location = 0) in vec3 worldPosition;
layout(location = 1) in vec3 worldNormal;
layout(location = 2) in vec2 texcoord;
layout(location = 3) in vec4 tint;
layout(set = 2, binding = 0) uniform sampler2D baseMap;
layout(set = 2, binding = 1) uniform sampler2D surfaceMap;
layout(set = 2, binding = 2) uniform sampler2D normalMap;
layout(set = 2, binding = 3) uniform sampler2D occlusionMap;
layout(set = 2, binding = 4) uniform sampler2D emissiveMap;
layout(set = 3, binding = 0) uniform Material {
    vec4 base;
    vec4 emissive;  // rgb, alpha cutoff
    vec4 surface;   // metallic, roughness, normal scale, occlusion strength
    vec4 eye;       // xyz, alpha mode (0 opaque, 1 mask, 2 blend)
    vec4 light;     // key light direction, unlit
    vec4 uvAxes;    // KHR_texture_transform, 2x2
    vec4 uvOffset;  // xy, has normal map, wireframe
};
layout(location = 0) out vec4 result;
const float PI = 3.14159265;
vec3 studio(vec3 d, float rough) {
    vec3 c = mix(vec3(.10, .10, .13), vec3(.62, .66, .78), smoothstep(-.6 - rough, .7 + rough, d.y));
    float soft = mix(.03, .7, rough), gain = mix(5., .9, sqrt(rough));
    c += vec3(1., .96, .9) * gain * smoothstep(.86 - soft, .9 + soft * .3, dot(d, normalize(vec3(.55, .65, .5))));
    c += vec3(.55, .7, 1.) * gain * .5 * smoothstep(.88 - soft, .92 + soft * .3, dot(d, normalize(vec3(-.8, .25, .3))));
    return c;
}
vec3 shade(vec3 n, vec3 v, vec3 l, vec3 radiance, vec3 albedo, vec3 f0, float metal, float rough) {
    vec3 h = normalize(v + l);
    float nl = max(dot(n, l), 0), nv = max(dot(n, v), 1e-3), nh = max(dot(n, h), 0), vh = max(dot(v, h), 0);
    float a = rough * rough, a2 = a * a, d = nh * nh * (a2 - 1) + 1;
    float k = (rough + 1) * (rough + 1) / 8;
    vec3 f = f0 + (1 - f0) * pow(1 - vh, 5);
    vec3 spec = f * (a2 / (PI * d * d)) / (4 * (nl * (1 - k) + k) * (nv * (1 - k) + k));
    return ((1 - f) * (1 - metal) * albedo / PI + spec) * radiance * nl;
}
void main() {
    vec2 uv = mat2(uvAxes.xy, uvAxes.zw) * texcoord + uvOffset.xy;
    vec4 color = base * tint * texture(baseMap, uv);
    if (eye.w > .5 && eye.w < 1.5 && color.a < emissive.a) discard;
    float alpha = eye.w > 1.5 ? color.a : 1;
    vec3 c;
    if (uvOffset.w > .5) {
        c = vec3(.55, .85, .95) * (.35 + .65 * abs(normalize(worldNormal).z));
    } else if (light.w > .5) {
        c = color.rgb;
    } else {
        vec3 n = normalize(worldNormal);
        if (!gl_FrontFacing) n = -n;
        if (uvOffset.z > .5) {
            vec3 px = dFdx(worldPosition), py = dFdy(worldPosition);
            vec2 ux = dFdx(uv), uy = dFdy(uv);
            vec3 t = cross(py, n) * ux.x + cross(n, px) * uy.x, b = cross(py, n) * ux.y + cross(n, px) * uy.y;
            float size = max(dot(t, t), dot(b, b));
            if (size > 1e-20) {
                vec3 m = texture(normalMap, uv).xyz * 2 - 1;
                m.xy *= surface.z;
                // Image space has v pointing down, glTF tangent space has green pointing up.
                n = normalize(mat3(t * inversesqrt(size), -b * inversesqrt(size), n) * m);
            }
        }
        vec3 s = texture(surfaceMap, uv).rgb;
        float rough = clamp(surface.y * s.g, .045, 1), metal = clamp(surface.x * s.b, 0, 1);
        vec3 v = normalize(eye.xyz - worldPosition), f0 = mix(vec3(.04), color.rgb, metal);
        float nv = max(dot(n, v), 0);
        c = shade(n, v, normalize(light.xyz), vec3(3., 2.9, 2.75), color.rgb, f0, metal, rough);
        c += shade(n, v, normalize(vec3(-.8, .25, .3)), vec3(.5, .6, .8), color.rgb, f0, metal, rough);
        vec4 r = rough * vec4(-1, -.0275, -.572, .022) + vec4(1, .0425, 1.04, -.04);
        float a004 = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
        vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
        float ao = mix(1., texture(occlusionMap, uv).r, surface.w);
        c += ao * (studio(n, 1) * color.rgb * (1 - metal) * .55 + studio(reflect(-v, n), rough) * (f0 * ab.x + ab.y) * .8);
        c += emissive.rgb * texture(emissiveMap, uv).rgb;
        c = clamp((c * (2.51 * c + .03)) / (c * (2.43 * c + .59) + .14), 0, 1);
    }
    result = vec4(pow(c, vec3(1 / 2.2)), alpha);
}
