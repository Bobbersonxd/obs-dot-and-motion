// Windowless check: starts OBS's engine (no window, no sound), loads the plugin, puts the Dot Image
// filter on a picture and saves the result as raw RGBA.
// render-check <plugin.so> <plugin data dir> <picture or .mp4> <out.rgba> [filter settings as JSON]
// Build: cmake --build build --target render-check
// Linux needs an X display (OBS's EGL graphics, no window is opened). Where OBS's own modules live differs per
// system; set these when the defaults (Arch Linux paths) are wrong:
//   DOTIMAGE_GRAPHICS   graphics module: libobs-opengl or libobs-d3d11
//   DOTIMAGE_CORE_BIN   folder holding image-source (and obs-ffmpeg) module files
//   DOTIMAGE_CORE_DATA  folder holding their data folders
// It fails (exit 1) if the result is empty or all one colour.
#include <obs.h>
#include <util/platform.h>
#include <util/dstr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <obs-nix-platform.h>
#include <X11/Xlib.h>
#endif

#if defined(_WIN32)
#define MOD_EXT ".dll"
#define DEF_GRAPHICS "libobs-d3d11"
#elif defined(__APPLE__)
#define MOD_EXT ".plugin"
#define DEF_GRAPHICS "libobs-opengl"
#else
#define MOD_EXT ".so"
#define DEF_GRAPHICS "libobs-opengl"
#endif

static const char *env_or(const char *name, const char *fallback)
{
	const char *v = getenv(name);
	return v && *v ? v : fallback;
}

// opens one of OBS's own modules (image-source, obs-ffmpeg) from DOTIMAGE_CORE_BIN / DOTIMAGE_CORE_DATA
static bool open_core(const char *name)
{
	struct dstr bin = {0}, data = {0};
#ifdef __APPLE__
	// macOS modules are bundles: the code and the data both live inside <name>.plugin
	const char *dir = env_or("DOTIMAGE_CORE_BIN", "/Applications/OBS.app/Contents/PlugIns");
	dstr_printf(&bin, "%s/%s.plugin/Contents/MacOS/%s", dir, name, name);
	dstr_printf(&data, "%s/%s.plugin/Contents/Resources", dir, name);
#else
	dstr_printf(&bin, "%s/%s%s", env_or("DOTIMAGE_CORE_BIN", "/usr/lib/obs-modules/core"), name, MOD_EXT);
	dstr_printf(&data, "%s/%s", env_or("DOTIMAGE_CORE_DATA", "/usr/share/obs/obs-modules/core"), name);
#endif
	obs_module_t *m = NULL;
	bool ok = obs_open_module(&m, bin.array, data.array) == MODULE_SUCCESS && obs_init_module(m);
	if (!ok)
		fprintf(stderr, "could not load %s\n", bin.array);
	dstr_free(&bin);
	dstr_free(&data);
	return ok;
}

static int fail(const char *what)
{
	fprintf(stderr, "FAIL: %s\n", what);
	return 1;
}

int main(int argc, char **argv)
{
	if (argc < 5)
		return fail("usage: render-check plugin.so datadir picture out.rgba [json]");
#ifdef __linux__
	Display *dpy = XOpenDisplay(NULL);
	if (!dpy)
		return fail("no X display");
	obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
	obs_set_nix_platform_display(dpy);
#endif
	if (!obs_startup("en-US", NULL, NULL))
		return fail("obs_startup");
	struct obs_video_info ovi = {
		.graphics_module = env_or("DOTIMAGE_GRAPHICS", DEF_GRAPHICS),
		.fps_num = 30, .fps_den = 1,
		.base_width = 1280, .base_height = 720,
		.output_width = 1280, .output_height = 720,
		.output_format = VIDEO_FORMAT_RGBA,
		.gpu_conversion = true,
		.colorspace = VIDEO_CS_709, .range = VIDEO_RANGE_FULL,
		.scale_type = OBS_SCALE_BILINEAR,
	};
	if (obs_reset_video(&ovi) != OBS_VIDEO_SUCCESS)
		return fail("obs_reset_video");

	obs_module_t *mod = NULL;
	if (!open_core("image-source"))
		return fail("image-source module");
	if (obs_open_module(&mod, argv[1], argv[2]) != MODULE_SUCCESS || !obs_init_module(mod))
		return fail("the Dot Image module did not load");

	obs_data_t *is = obs_data_create();
	// a video file is played through the media source, which hands frames over the way a camera does
	int video = strstr(argv[3], ".mp4") != NULL;
	if (video && !open_core("obs-ffmpeg"))
		return fail("obs-ffmpeg module");
	obs_data_set_string(is, video ? "local_file" : "file", argv[3]);
	obs_data_set_bool(is, "is_local_file", true);
	obs_data_set_bool(is, "looping", true);
	obs_source_t *src = obs_source_create(video ? "ffmpeg_source" : "image_source", "picture", is, NULL);
	if (video) obs_source_inc_showing(src), obs_source_inc_active(src);
	obs_data_t *fs = argc > 5 ? obs_data_create_from_json(argv[5]) : obs_data_create();
	if (!fs)
		return fail("bad settings JSON");
	obs_source_t *filter = obs_source_create_private("dotimage_filter", "dots", fs);
	if (!src || !filter)
		return fail("could not create the source or the filter");
	obs_source_filter_add(src, filter);
	os_sleep_ms(video ? 1500 : 400); // a few ticks of the video thread

	uint32_t w = obs_source_get_width(src), h = obs_source_get_height(src);
	if (!w || !h)
		return fail("the picture did not load");

	obs_enter_graphics();
	gs_texrender_t *tr = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!gs_texrender_begin(tr, w, h))
		return fail("texrender");
	struct vec4 clear = {0};
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, (float)w, 0.0f, (float)h, -100.0f, 100.0f);
	obs_source_video_render(src);
	gs_texrender_end(tr);
	gs_stagesurf_t *stage = gs_stagesurface_create(w, h, GS_RGBA);
	gs_stage_texture(stage, gs_texrender_get_texture(tr));
	uint8_t *px;
	uint32_t line;
	int ok = gs_stagesurface_map(stage, &px, &line);
	uint64_t seen = 0, lo = 255 * 3, hi = 0;
	if (ok) {
		FILE *f = fopen(argv[4], "wb");
		for (uint32_t y = 0; y < h; y++) {
			const uint8_t *row = px + (size_t)y * line;
			if (f)
				fwrite(row, 4, w, f);
			for (uint32_t x = 0; x < w; x++) {
				const uint8_t *p = row + x * 4;
				uint64_t b = (uint64_t)p[0] + p[1] + p[2];
				seen += p[3] > 0;
				lo = b < lo ? b : lo;
				hi = b > hi ? b : hi;
			}
		}
		if (f)
			fclose(f);
		gs_stagesurface_unmap(stage);
	}
	gs_stagesurface_destroy(stage);
	gs_texrender_destroy(tr);
	obs_leave_graphics();
	if (!ok)
		return fail("reading the result back");

	// dots on a black backdrop: something must be drawn, and not all one colour
	if (!seen || hi - lo < 60)
		return fail("the result is empty or flat");
	printf("OK %ux%u (brightness range %llu..%llu)\n", w, h, (unsigned long long)lo, (unsigned long long)hi);
	obs_source_release(src);
	obs_source_release(filter);
	obs_data_release(is);
	obs_data_release(fs);
	obs_shutdown();
	return 0;
}
