shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
// Metal, plastic, paint, rubber, ceramic and paper: colour times the room's light, plus the
// room mirrored in it.

#include "common.gdshaderinc"

uniform vec3 color = vec3(0.8);
uniform float metal = 0.0;
uniform float rough = 0.5;
uniform float glow = 0.0; // lamps: brightness of their own light when switched on

instance uniform vec4 extra : instance_index(1) = vec4(0.0, 0.0, 0.0, 0.0); // x: lamp on

varying vec3 at;
varying vec3 n;
varying vec3 lit;

void vertex() {
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	n = normalize(mat3(MODEL_MATRIX) * NORMAL);
	lit = tint.rgb * COLOR.rgb * light_from(at, n);
}

void fragment() {
	vec3 eye = normalize(at - CAMERA_POSITION_WORLD);
	vec3 normal = normalize(n);
	float edge = fresnel(-dot(eye, normal));
	vec3 mirrored = room_seen(at, reflect(eye, normal), rough * 6.5, tint.rgb);
	// Little light at this place also means a dimmer room in the reflection.
	mirrored *= clamp(dot(tint.rgb, vec3(0.6)), 0.0, 1.0);
	float gloss = (1.0 - rough) * (1.0 - rough);
	vec3 plain = mix(color * lit, mirrored, 0.05 * gloss + edge * 0.7 * gloss);
	vec3 shiny = mirrored * mix(color * 1.25, vec3(1.0), edge) + color * lit * 0.22;
	vec3 c = mix(plain, shiny, metal);
	c += color * glow * extra.x;
	c += HIGHLIGHT * tint.a * (0.05 + 0.5 * pow(1.0 - clamp(-dot(eye, normal), 0.0, 1.0), 2.0));
	ALBEDO = c;
}
