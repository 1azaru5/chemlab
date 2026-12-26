shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, shadows_disabled, fog_disabled;
// Soft dark patch where an object stands. UV runs from -1 to 1 over the object's footprint
// and goes on to 1 + soft.
#include "common.gdshaderinc"

uniform vec2 footprint = vec2(0.04); // half size, metres
uniform float corner = 1.0;          // 1 round, 0 square
uniform float strength = 0.6;
uniform float spread = 0.03;         // metres

varying vec2 p;

void vertex() {
	p = VERTEX.xz * 2.0 * (footprint + spread);
	VERTEX.xz = p;
}

void fragment() {
	float r = min(footprint.x, footprint.y) * mix(0.12, 0.999, corner);
	vec2 q = abs(p) - footprint + r;
	float d = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
	float a = clamp(1.0 - (d + spread * 0.35) / (spread * 1.35), 0.0, 1.0);
	ALBEDO = vec3(0.0);
	ALPHA = a * a * (3.0 - 2.0 * a) * strength;
}
