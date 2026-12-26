shader_type spatial;
render_mode unshaded, blend_mix, cull_disabled, depth_draw_never, shadows_disabled, fog_disabled;
// Flat safety glass: a faint green tint and the room mirrored in it.

#include "room_common.gdshaderinc"

uniform vec3 tint = vec3(0.55, 0.68, 0.62);

varying vec3 world_position;
varying vec3 world_normal;

void vertex() {
	world_position = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = mat3(MODEL_MATRIX) * NORMAL;
}

void fragment() {
	vec3 eye = normalize(world_position - CAMERA_POSITION_WORLD);
	vec3 n = normalize(world_normal);
	n = faceforward(n, eye, n);
	float k = 1.0 - clamp(-dot(eye, n), 0.0, 1.0);
	float share = 0.08 + 0.92 * k * k * k * k * k;
	vec3 mirrored = room_reflection(world_position, reflect(eye, n), 1.0);
	float body = 0.05;
	ALPHA = share + body * (1.0 - share);
	ALBEDO = (mirrored * share + tint * body * (1.0 - share)) / ALPHA;
}
