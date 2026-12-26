// Contents of a Container (ADR-0008). Drawn on the far side of the liquid mesh. For each pixel
// the way of the light through the Contents is calculated: it leaves the liquid at the drawn
// point and enters through the wall, taken as a cone, or through the level surface. Planes cut
// that way into layers, so every colour is worked out from the real depth.
//
// Heights and depths are metres in the model's own space, where y = 0 is the inside bottom.
#include "common.gdshaderinc"

#ifdef SHELF
// Many Containers in one MultiMesh. Custom data: absorption per cm in rgb, height in a.
uniform vec2 cone = vec2(0.04, 0.0);
#define LAYERS 1
#else
uniform vec2 cone = vec2(0.03, 0.0); // inner radius at y = 0, and its growth per metre
uniform vec3 tops = vec3(0.0);       // top of each liquid layer
uniform vec3 absorb_0 = vec3(0.0);   // natural absorption per metre
uniform vec3 absorb_1 = vec3(0.0);
uniform vec3 absorb_2 = vec3(0.0);
uniform vec3 murk = vec3(0.0);       // scattering per metre in each layer
uniform float murk_fall = 0.0;       // how much the cloud has sunk: 0 even, 1 clear on top
uniform vec3 murk_color = vec3(1.0);
uniform vec3 solid_color = vec3(1.0);
uniform float solid_top = 0.0;
uniform float vortex = 0.0;          // depth of the hollow made by stirring
uniform vec2 slosh = vec2(0.0);      // slope of the surface along local x and z
#define LAYERS 3
#endif

varying vec3 here;
varying vec3 at;
varying vec3 light;
varying flat vec3 eye_at;
varying flat vec3 up;
#ifdef SHELF
varying flat vec4 shelf_layer;
#endif

void vertex() {
	here = VERTEX;
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	mat3 turn = mat3(MODEL_MATRIX);
	eye_at = (inverse(MODEL_MATRIX) * vec4(CAMERA_POSITION_WORLD, 1.0)).xyz;
	up = normalize(vec3(0.0, 1.0, 0.0) * turn);
	light = tint.rgb * COLOR.rgb;
#ifdef SHELF
	shelf_layer = INSTANCE_CUSTOM;
#else
	up -= vec3(slosh.x, 0.0, slosh.y);
#endif
}

struct Way {
	vec3 dir;       // local direction of view
	vec3 entry;     // local point where the light path enters the wall
	vec3 lengths;   // metres in each liquid layer
	float solid;    // metres in the settled solid
	float total;    // metres in liquid
	float side;     // 0 through the middle, 1 along the edge
	bool from_top;  // entered through the level surface
	float middle;   // mean height in the liquid
	float top;
};

float part(float low, float high, float from, float to) {
	return clamp(min(high, to) - max(low, from), 0.0, high - low) / (high - low);
}

#ifndef SHELF
int liquid_layers() {
	return tops.y > tops.x ? 2 : 1;
}
#endif

Way trace() {
	Way w;
	vec3 d = here - eye_at;
	float far = length(d);
	d /= far;
	float r = cone.x + cone.y * eye_at.y;
	float a = dot(d.xz, d.xz) - cone.y * cone.y * d.y * d.y;
	float b = dot(eye_at.xz, d.xz) - cone.y * d.y * r;
	float c = dot(eye_at.xz, eye_at.xz) - r * r;
	float inside = b * b - a * c;
	float near = 0.0;
	if (c > 0.0) {
		near = inside > 0.0 ? (-b - sqrt(inside)) / (abs(a) < 1e-6 ? 1e-6 : a) : far - 0.0004;
	}
	near = clamp(near, 0.0, far);
	w.dir = d;
	w.entry = eye_at + d * near;
	float h0 = dot(up, w.entry);
	float h1 = dot(up, here);
	float low = min(h0, h1) - 5e-6;
	float high = max(h0, h1) + 5e-6;
	float run = far - near;
#ifdef SHELF
	w.top = shelf_layer.a * up.y;
	w.solid = 0.0;
	w.lengths = vec3(part(low, high, -1.0, w.top) * run, 0.0, 0.0);
	w.middle = 0.0;
	w.side = 0.0;
#else
	vec2 across = normalize(d.xz + vec2(1e-6));
	vec2 out_from = normalize(w.entry.xz + vec2(1e-6));
	w.side = abs(across.x * out_from.y - across.y * out_from.x);
	vec3 t = tops * up.y;
	float bed = solid_top > 0.0 ? solid_top * up.y : -1.0;
	w.top = max(t.z, bed);
	w.solid = solid_top > 0.0 ? part(low, high, -1.0, bed) * run : 0.0;
	w.lengths = vec3(part(low, high, bed, max(t.x, bed)), part(low, high, max(t.x, bed), max(t.y, bed)),
			part(low, high, max(t.y, bed), max(t.z, bed))) * run;
	if (vortex > 0.0) {
		// The hollow takes liquid from the middle and lifts it at the wall.
		float floor_at = t.z - 0.5 * vortex;
		float rim_at = t.z + 0.5 * vortex;
		float level = clamp((0.5 * (max(low, floor_at) + min(high, rim_at)) - floor_at) / vortex, 0.0, 1.0);
		float full = 1.0 - sqrt(level) * sqrt(max(1.0 - w.side * w.side, 0.0));
		float bowl = part(low, high, floor_at, rim_at) * run * full;
		float flat_part = part(low, high, floor_at, t.z) * run;
		float change = bowl - flat_part;
		if (liquid_layers() > 1) {
			w.lengths.y = max(w.lengths.y + change, 0.0);
		} else {
			w.lengths.x = max(w.lengths.x + change, 0.0);
		}
	}
	w.middle = 0.5 * (max(low, bed) + min(high, w.top));
#endif
	w.total = w.lengths.x + w.lengths.y + w.lengths.z;
	w.from_top = h0 > w.top;
	return w;
}

vec3 taken(Way w, float share) {
#ifdef SHELF
	return exp(-shelf_layer.rgb * 100.0 * w.lengths.x * share);
#else
	return exp(-(absorb_0 * w.lengths.x + absorb_1 * w.lengths.y + absorb_2 * w.lengths.z) * share);
#endif
}

// Direction of the picture seen through a round body of water: it bends towards the axis twice.
vec3 bend(Way w) {
	vec2 inward = -normalize(w.entry.xz + vec2(1e-6));
	float s = w.side;
	float turn = 0.5 * s + 0.95 * pow(s, 8.0);
	vec2 across = normalize(w.dir.xz + vec2(1e-6));
	vec2 aside = inward - across * dot(inward, across);
	aside = normalize(aside + vec2(1e-6));
	float flat_part = length(w.dir.xz);
	vec2 turned = across * cos(turn) + aside * sin(turn);
	return vec3(turned.x * flat_part, w.dir.y, turned.y * flat_part);
}

#ifndef SHELF
// Cloudy liquid and settled solid. rgb is the colour, a the share of the background they hide.
vec4 body(Way w) {
	float radius = max(cone.x + cone.y * w.middle, 0.002);
	float sunk = clamp(1.0 + murk_fall * (1.0 - 2.0 * w.middle / max(w.top, 0.001)), 0.02, 2.0);
	float thick = dot(murk, w.lengths) * sunk;
	float hidden = 1.0 - exp(-thick);
	// Light comes from above and all sides, so a round body is a little darker at its edge.
	float shade = w.from_top ? 1.6 : mix(1.45, 1.0, w.side * w.side * w.side);
	float free_way = clamp(1.0 / max(thick, 0.001), 0.0, 1.0);
	vec3 c = murk_color * light * shade * mix(vec3(1.0), taken(w, free_way), 0.8);
	if (w.solid > 0.0) {
		// Where the bed is first met: on its top, or behind the glass wall.
		float bed = solid_top;
		bool on_top = w.entry.y > bed && w.dir.y < 0.0;
		vec3 p = on_top ? w.entry + w.dir * ((bed - w.entry.y) / w.dir.y) : w.entry;
		vec2 grain_at = on_top ? p.xz : vec2(atan(p.x, p.z) * radius, p.y);
		float grain = value_noise(grain_at * 2600.0) * 0.4 + value_noise(grain_at * 900.0) * 0.3 + value_noise(grain_at * 260.0) * 0.3;
		vec3 s = solid_color * light * (on_top ? 1.6 : 0.92 * shade) * (0.72 + 0.46 * grain);
		vec3 clear = on_top ? taken(w, 1.0) : vec3(1.0);
		float cover = smoothstep(0.0, 0.0012, w.solid);
		float before = on_top ? hidden : 0.0;
		c = mix(s * clear, c, before);
		hidden = max(cover, hidden);
	}
	return vec4(c, hidden);
}
#endif
