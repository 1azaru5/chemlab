shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
// Paper label of a Reagent bottle. All labels share one picture; each bottle shows its own part.
#include "common.gdshaderinc"

uniform sampler2D page : filter_linear_mipmap_anisotropic, repeat_disable, hint_default_white;

instance uniform vec4 extra : instance_index(1) = vec4(0.0, 0.0, 0.0, 0.0); // corner and size in the page

varying flat vec4 cell;
varying vec3 lit;
varying vec3 at;
varying vec3 n;

void vertex() {
	cell = extra.z > 0.0 ? extra : INSTANCE_CUSTOM;
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	n = normalize(mat3(MODEL_MATRIX) * NORMAL);
	lit = tint.rgb * COLOR.rgb * light_from(at, n);
}

void fragment() {
	// The first corner of the page is kept blank for bottles without a label.
	vec3 ink = cell.z > 0.0 ? texture(page, cell.xy + UV * cell.zw).rgb : vec3(0.95, 0.95, 0.93);
	float facing = clamp(dot(normalize(CAMERA_POSITION_WORLD - at), normalize(n)), 0.0, 1.0);
	ALBEDO = ink * lit + HIGHLIGHT * tint.a * (0.05 + 0.4 * (1.0 - facing) * (1.0 - facing));
}
