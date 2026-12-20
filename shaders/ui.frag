#version 450

layout(set = 0, binding = 0) uniform sampler2D tex;

layout(location = 0) in vec2 fragUV;
layout(location = 1) in vec4 fragColor;
layout(location = 2) in vec2 fragAt;          // from the middle of the shape
layout(location = 3) flat in vec2 fragHalf;   // half its size
layout(location = 4) flat in vec4 fragRadii;  // top left, top right, bottom right, bottom left
layout(location = 5) flat in vec4 fragExtra;  // border: left, right, top, bottom. Picture: a colour over it
layout(location = 6) flat in int fragKind;

layout(location = 0) out vec4 outColor;

const int TEXT = 0, SOLID = 1, PICTURE = 2, BORDER = 3;

// Distance to the edge of a box with round corners; negative inside
float roundBox(vec2 p, vec2 halfSize, vec4 radii) {
    float r = p.x < 0.0 ? (p.y < 0.0 ? radii.x : radii.w) : (p.y < 0.0 ? radii.y : radii.z);
    vec2 q = abs(p) - halfSize + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    if (fragKind == TEXT) {   // the texture says how much of the pixel the letter covers
        outColor = vec4(fragColor.rgb, fragColor.a * texture(tex, fragUV).r);
        return;
    }

    vec4 color = fragColor;
    if (fragKind == PICTURE) {
        color *= texture(tex, fragUV);
        color.rgb = mix(color.rgb, fragExtra.rgb, fragExtra.a);
    }

    float px = max(fwidth(fragAt.x), 1e-4);   // one pixel, to smooth the edge over
    if (fragRadii != vec4(0.0)) color.a *= clamp(0.5 - roundBox(fragAt, fragHalf, fragRadii) / px, 0.0, 1.0);

    if (fragKind == BORDER) {   // without the inside, which has corners of its own
        vec2 lo = -fragHalf + fragExtra.xz, hi = fragHalf - fragExtra.yw;
        if (lo.x < hi.x && lo.y < hi.y) {
            vec4 wide = vec4(max(fragExtra.x, fragExtra.z), max(fragExtra.y, fragExtra.z), max(fragExtra.y, fragExtra.w), max(fragExtra.x, fragExtra.w));
            vec4 radii = max(fragRadii - wide, 0.0);
            color.a *= clamp(0.5 + roundBox(fragAt - (lo + hi) * 0.5, (hi - lo) * 0.5, radii) / px, 0.0, 1.0);
        }
    }
    outColor = color;
}
