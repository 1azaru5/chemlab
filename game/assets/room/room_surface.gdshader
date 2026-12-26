shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
// Room surfaces: colour times baked light, plus a reflection of the room. No live lights.

#include "room_common.gdshaderinc"

uniform sampler2D surface : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D light_map : filter_linear, repeat_disable;
uniform float base_reflection = 0.04; // share reflected when looking straight at the surface
uniform float grazing_reflection = 0.6; // share reflected at a flat angle
uniform float reflection_blur = 3.0; // mipmap level of the panorama
uniform float metal = 0.0;

varying vec3 world_position;
varying vec3 world_normal;

void vertex() {
	world_position = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = mat3(MODEL_MATRIX) * NORMAL;
}

void fragment() {
	vec4 texel = texture(surface, UV);
	vec3 color = texel.rgb * COLOR.rgb;
	vec3 light = texture(light_map, UV2).rgb;
	vec3 lit = color * light;
	if (grazing_reflection > 0.0) {
		vec3 eye = normalize(world_position - CAMERA_POSITION_WORLD);
		vec3 n = normalize(world_normal);
		float facing = clamp(-dot(eye, n), 0.0, 1.0);
		float k = 1.0 - facing;
		float share = mix(base_reflection, grazing_reflection, k * k * k * k * k) * texel.a;
		// Places that little light reaches do not see the bright parts of the room either.
		float open = clamp(dot(light, vec3(0.4)), 0.0, 1.0);
		vec3 mirrored = room_reflection(world_position, reflect(eye, n), reflection_blur) * open;
		lit = mix(lit, mirrored * mix(vec3(1.0), color, metal), share);
	}
	// A trace of noise hides colour steps on the large plain walls.
	float grain = fract(52.9829189 * fract(dot(FRAGCOORD.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
	ALBEDO = max(lit + grain * 0.0035, vec3(0.0));
}
