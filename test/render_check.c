// Windowless check: starts OBS's engine (no window, no sound), loads the plugin, puts the Dot Image
// filter on a picture and saves the result as raw RGBA.
// render-check <plugin.so> <plugin data dir> <picture or .mp4> <out.rgba> [filter settings as JSON]
// Needs an X display (it uses OBS's EGL graphics without opening a window). The OBS core module paths
// below are where Arch Linux puts them; change them for other systems.
// Build: cmake --build build --target render-check
#include <obs.h>
#include <obs-nix-platform.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>

static int fail(const char *what)
{
	fprintf(stderr, "FAIL: %s\n", what);
	return 1;
}

int main(int argc, char **argv)
{
	if (argc < 5)
		return fail("usage: render-check plugin.so datadir picture out.rgba [json]");
	Display *dpy = XOpenDisplay(NULL);
	if (!dpy)
		return fail("no X display");
	obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
	obs_set_nix_platform_display(dpy);
	if (!obs_startup("en-US", NULL, NULL))
		return fail("obs_startup");
	struct obs_video_info ovi = {
		.graphics_module = "libobs-opengl",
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

	obs_module_t *img = NULL, *mod = NULL;
	if (obs_open_module(&img, "/usr/lib/obs-modules/core/image-source.so", "/usr/share/obs/obs-modules/core/image-source") != MODULE_SUCCESS ||
	    !obs_init_module(img))
		return fail("image-source module");
	if (obs_open_module(&mod, argv[1], argv[2]) != MODULE_SUCCESS || !obs_init_module(mod))
		return fail("the Dot Image module did not load");

	obs_data_t *is = obs_data_create();
	// a video file is played through the media source, which hands frames over the way a camera does
	int video = strstr(argv[3], ".mp4") != NULL;
	obs_module_t *ff = NULL;
	if (video && (obs_open_module(&ff, "/usr/lib/obs-modules/core/obs-ffmpeg.so", "/usr/share/obs/obs-modules/core/obs-ffmpeg") != MODULE_SUCCESS ||
		      !obs_init_module(ff)))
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
	usleep(video ? 1500000 : 400000); // a few ticks of the video thread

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
	if (ok) {
		FILE *f = fopen(argv[4], "wb");
		for (uint32_t y = 0; y < h; y++)
			fwrite(px + (size_t)y * line, 4, w, f);
		fclose(f);
		gs_stagesurface_unmap(stage);
	}
	gs_stagesurface_destroy(stage);
	gs_texrender_destroy(tr);
	obs_leave_graphics();
	if (!ok)
		return fail("reading the result back");

	printf("OK %ux%u\n", w, h);
	obs_source_release(src);
	obs_source_release(filter);
	obs_data_release(is);
	obs_data_release(fs);
	obs_shutdown();
	return 0;
}
