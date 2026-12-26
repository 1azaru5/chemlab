shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
// Dry solid lying in a heap: rough, grainy, lit by the room.
#include "common.gdshaderinc"

uniform vec3 color = vec3(0.95);

varying vec3 at;
varying vec3 n;
varying vec3 local;
varying float up;

void vertex() {
	float lump = value_noise(VERTEX.xz * 9.0 + 3.0) - 0.5;
	VERTEX.y *= 1.0 + 0.35 * lump;
	VERTEX.xz *= 1.0 + 0.16 * (value_noise(NORMAL.xz * 3.0 + 7.0) - 0.5);
	up = VERTEX.y;
	local = mat3(MODEL_MATRIX) * VERTEX;
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	n = NORMAL;
}

void fragment() {
	vec2 g = local.xz * 1900.0;
	vec3 rough = vec3(value_noise(g) - 0.5, 0.0, value_noise(g + 31.7) - 0.5);
	vec3 normal = normalize(normalize(n) + rough * 0.55);
	vec3 lit = tint.rgb * light_from(at, normal);
	float grain = value_noise(g * 1.9);
	// Little light gets to the foot, and between the grains.
	float open = mix(0.45, 1.0, smoothstep(0.0, 0.3, up)) * (0.95 + 0.45 * grain);
	ALBEDO = color * lit * open + HIGHLIGHT * tint.a * 0.08;
}
