shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
// Lamps and the view outside: they give light instead of receiving it.

uniform sampler2D picture : source_color, filter_linear_mipmap, repeat_disable, hint_default_white;
uniform vec3 brightness = vec3(1.0);

void fragment() {
	ALBEDO = texture(picture, UV).rgb * COLOR.rgb * brightness;
}
