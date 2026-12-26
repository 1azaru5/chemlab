shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
// Liquid crystal display of an instrument. The text is drawn in front of it.
#include "common.gdshaderinc"

uniform vec3 color = vec3(0.56, 0.66, 0.58);

varying vec3 at;
varying vec3 n;

void vertex() {
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	n = mat3(MODEL_MATRIX) * NORMAL;
}

void fragment() {
	vec3 eye = normalize(at - CAMERA_POSITION_WORLD);
	vec3 normal = normalize(n);
	vec2 edge = smoothstep(vec2(0.0), vec2(0.05, 0.10), UV) * smoothstep(vec2(0.0), vec2(0.05, 0.10), 1.0 - UV);
	vec3 c = color * (0.45 + 0.5 * tint.rgb) * mix(0.72, 1.0, edge.x * edge.y);
	vec3 mirrored = room_seen(at, reflect(eye, normal), 1.5, tint.rgb) * clamp(dot(tint.rgb, vec3(0.6)), 0.0, 1.0);
	ALBEDO = mix(c, mirrored, 0.04 + 0.6 * fresnel(-dot(eye, normal))) + HIGHLIGHT * tint.a * 0.08;
}
