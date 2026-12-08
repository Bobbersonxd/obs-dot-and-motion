// Shared by Dot and Motion's filters: loading shaders, taking the source's picture, frame timing,
// the palette list, and the motion memory (Motion Trail and Motion Reveal both notice movement the same way).
#pragma once
#include <obs-module.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>

#ifndef DAM_VERSION
#define DAM_VERSION "dev"
#endif

gs_effect_t *mt_load_effect(const char *file);
void mt_setf(gs_effect_t *e, const char *name, float v);
void mt_setv2(gs_effect_t *e, const char *name, float x, float y);
void mt_setv4(gs_effect_t *e, const char *name, const struct vec4 *v);
void mt_settex(gs_effect_t *e, const char *name, gs_texture_t *t);

// the size the filter is drawn at (0 when there is nothing to draw)
bool mt_target_size(obs_source_t *ctx, uint32_t *w, uint32_t *h);
// the source as it comes (everything before this filter), into `tr`
bool mt_take_picture(obs_source_t *ctx, gs_texrender_t *tr, uint32_t w, uint32_t h);
// draws `e`'s technique over the whole of `tr` (blend: replace)
bool mt_draw_into(gs_texrender_t *tr, uint32_t w, uint32_t h, gs_effect_t *e, const char *technique, gs_texture_t *t);

// OBS may draw a source several times a frame (preview, program, projectors): true only the first time in
// each video frame, with the seconds since the last one in *dt (0 the first time, at most half a second)
bool mt_new_frame(uint64_t *last, float *dt);

// Palettes: "Colours" lists. The shader's palette ids are 1..6 (Thermal .. Amber), in mt-palettes.effect.
#define MT_PALETTES 6
void mt_add_palettes(obs_property_t *list, int first_value);
// "Dot shape" list, setting "shape": the ids of mt-shapes.effect (as Dot Image's)
void mt_add_shapes(obs_properties_t *props);

#define MT_SMALL_W 128
#define MT_SMALL_H 64
#define MT_LEVELS 8 // 128x64, 64x32 .. 1x1

// Motion memory, per pixel: r the brightness the picture had, g how much it moved (fading slowly).
struct mt_memory {
	gs_texrender_t *state[2]; // kept in turns: one read, one written
	int now;
	float age;  // seconds since the memory started
	bool fresh; // start again from the next picture
	bool have;  // a memory exists
	// how much changed and where: a halving chain from MT_SMALL_W x MT_SMALL_H down to 1x1, and the
	// smoothed heart of the movement (1x1, kept in turns)
	gs_texrender_t *small[MT_LEVELS];
	gs_texrender_t *heart[2];
	int hnow;
	bool hhave; // the heart is known
	// settings: ignore changes over most of the picture at once; fade far from the movement first
	bool steady, far_first;
};
void mt_memory_init(struct mt_memory *m);
void mt_memory_free(struct mt_memory *m);
// one step with the picture `pic`, using the effect's "Update" technique (motion-trail.effect)
void mt_memory_step(struct mt_memory *m, gs_effect_t *e, gs_texture_t *pic, uint32_t w, uint32_t h, float dt, float fade,
		    float sensitivity);
gs_texture_t *mt_memory_texture(struct mt_memory *m);
// before drawing with another technique of motion-trail.effect (OpenGL wants these set in every pass)
void mt_memory_draw_values(gs_effect_t *e);

// A picture kept from frame to frame (two buffers in turns, half floats): Strobe, Heat Map, Pushable Dots
struct mt_keep {
	gs_texrender_t *state[2];
	int now;
	bool have;
};
void mt_keep_init(struct mt_keep *k);
void mt_keep_free(struct mt_keep *k);
// the last result (NULL before the first)
gs_texture_t *mt_keep_texture(struct mt_keep *k);
// draws `technique` into the other buffer (`e`'s "state" is set to the last result, or to `start` before
// the first) and makes it the result
bool mt_keep_step(struct mt_keep *k, gs_effect_t *e, const char *technique, uint32_t w, uint32_t h, gs_texture_t *start);

// the filters (one file each)
extern struct obs_source_info mt_dot_image;
extern struct obs_source_info mt_motion_trail;
extern struct obs_source_info mt_glow;
extern struct obs_source_info mt_colour_map;
extern struct obs_source_info mt_echo;
extern struct obs_source_info mt_outline;
extern struct obs_source_info mt_reveal;
extern struct obs_source_info mt_strobe;
extern struct obs_source_info mt_heat;
extern struct obs_source_info mt_push;
extern struct obs_source_info mt_fly;
extern struct obs_source_info mt_smoke;
extern struct obs_source_info mt_sparks;
extern struct obs_source_info mt_sound;
extern struct obs_source_info mt_dot_transition;
