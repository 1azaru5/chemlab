// Reflections of the room, looked up in the baked panorama. The room is treated as a box, so
// that the windows and lamps appear where they really are and move correctly as you walk.
uniform sampler2D room_panorama : filter_linear_mipmap, repeat_enable, hint_default_black;
uniform vec3 room_min = vec3(-4.5, 0.0, -3.5);
uniform vec3 room_max = vec3(4.5, 3.0, 3.5);
uniform vec3 panorama_at = vec3(-0.35, 1.85, 0.0);

vec3 room_reflection(vec3 position, vec3 direction, float blur) {
	vec3 d = direction + vec3(1e-5);
	vec3 walls = (mix(room_min, room_max, step(vec3(0.0), d)) - position) / d;
	vec3 r = position + d * max(min(walls.x, min(walls.y, walls.z)), 0.0) - panorama_at;
	vec2 uv = vec2(atan(r.x, -r.z) / TAU, acos(clamp(r.y / length(r), -1.0, 1.0)) / PI);
	return textureLod(room_panorama, uv, blur).rgb;
}
