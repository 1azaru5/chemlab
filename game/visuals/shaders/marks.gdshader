shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled, depth_draw_never;
// Printed lines, numbers and words. The shape is in the picture's alpha.

#include "common.gdshaderinc"

uniform sampler2D print : filter_linear_mipmap_anisotropic, repeat_disable;
uniform vec3 color = vec3(0.97);

varying vec3 lit;

void vertex() {
	vec3 at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	lit = tint.rgb * COLOR.rgb * light_from(at, normalize(mat3(MODEL_MATRIX) * NORMAL));
}

void fragment() {
	ALBEDO = color * lit * 1.1;
	ALPHA = texture(print, UV).a;
}
