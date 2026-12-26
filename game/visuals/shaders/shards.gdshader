shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;
// Broken pieces, seen from both sides. They have to be found on a black bench and on a pale floor,
// so every piece has a dark green body, as thick glass has seen from its side, and an edge that
// is white where it faces the room's light and dark where it does not.
#include "common.gdshaderinc"

varying vec3 at;
varying vec3 n;
varying float out_from; // 0 in the middle of a piece, 1 at its edge

void vertex() {
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	n = mat3(MODEL_MATRIX) * NORMAL;
	out_from = UV.x;
}

void fragment() {
	vec3 eye = normalize(at - CAMERA_POSITION_WORLD);
	vec3 normal = normalize(n);
	normal = faceforward(normal, eye, normal);
	float facing = clamp(-dot(eye, normal), 0.0, 1.0);
	vec3 mirrored = room_seen(at, reflect(eye, normal), 1.0, tint.rgb);
	float glint = clamp(0.12 + 0.9 * fresnel(facing), 0.0, 1.0);
	float line = smoothstep(0.80, 0.9, out_from);
	float lit = smoothstep(-0.25, 0.25, dot(normalize(normal.xz + vec2(1e-4)), vec2(0.6, 0.8)));
	vec3 body = vec3(0.30, 0.45, 0.42) * tint.rgb;
	vec3 edge = mix(vec3(0.10, 0.22, 0.20), vec3(1.25), lit) * tint.rgb;
	vec3 c = mix(mix(body, mirrored * (0.6 + 1.1 * mirrored), glint), edge, line);
	ALBEDO = c + HIGHLIGHT * tint.a * 0.35;
	ALPHA = mix(0.42, 0.95, max(line, tint.a * 0.4));
}
