shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
// Dry solids in the bottles of a ReagentShelf, seen through the glass. Custom data: colour, height.
#include "common.gdshaderinc"

uniform vec2 cone = vec2(0.04, 0.0);

varying vec3 here;
varying vec3 lit;
varying flat vec4 fill;

void vertex() {
	fill = INSTANCE_CUSTOM;
	VERTEX.y = min(VERTEX.y, fill.a);
	here = VERTEX;
	vec3 at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	lit = tint.rgb * COLOR.rgb * light_from(at, normalize(mat3(MODEL_MATRIX) * NORMAL)) * mix(1.0, 0.85, step(NORMAL.y, 0.5));
}

void fragment() {
	vec2 p = vec2(atan(here.x, here.z) * cone.x, here.y) + here.xz * 0.5;
	float grain = value_noise(p * 1500.0) * 0.6 + value_noise(p * 420.0) * 0.4;
	ALBEDO = fill.rgb * lit * (0.84 + 0.28 * grain);
}
