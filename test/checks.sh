#!/usr/bin/env bash
# Every check, the same on Linux, macOS and Windows (Git Bash): draws with each filter through render-check,
# windowless and silent, and fails if a result is wrong.
#   test/checks.sh <render-check> <plugin file> <plugin data folder> [folder for the results]
# CHECK_CORE_BIN / CHECK_CORE_DATA / CHECK_GRAPHICS are passed on to render-check (see render_check.c).
# ONLY=<regex> runs just the checks whose names match. STRESS=n runs the Motion Trail check n more times first (to hunt a rare crash).
# A check that fails is tried once more; if that passes it is listed as "flaky" (and the run still passes).
set -u
RC=$1
here="$(cd "$(dirname "$0")" && pwd)"
# (Windows programs want D:/... paths, not Git Bash's /d/...)
P() { if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s' "$1"; fi; }
PLUGIN="$(P "$2")"
DATA="$(P "$3")"
SHOTS="${4:-$PWD/shots}"
mkdir -p "$SHOTS"
T="$(P "$here")"
failed=() flaky=()

run() { # name, picture, settings JSON, then VAR=value ... for render-check
	local name=$1 input=$2 json=$3 try code
	shift 3
	if [ -n "${ONLY:-}" ] && ! [[ $name =~ $ONLY ]]; then return 0; fi
	for try in 1 2; do
		env "$@" "$RC" "$PLUGIN" "$DATA" "$T/$input" "$(P "$SHOTS/$name.rgba")" "$json" >"$SHOTS/$name.log" 2>&1
		code=$?
		if [ $code -eq 0 ]; then
			echo "ok      $name  $(grep -aE '^(motion|changed|transition):' "$SHOTS/$name.log" | tr '\n' ' ')"
			[ $try -eq 2 ] && flaky+=("$name")
			return 0
		fi
		echo "FAILED  $name (exit code $code, try $try)"
		grep -aE '^(FAIL|CRASH|  |motion:|changed:|transition:)' "$SHOTS/$name.log" | head -40
		grep -aq '^FAIL' "$SHOTS/$name.log" || {
			echo "  (no FAIL line: it crashed or was stopped; before that the log said:)"
			grep -avE '^(CRASH|  )' "$SHOTS/$name.log" | tail -12
		}
		cp "$SHOTS/$name.log" "$SHOTS/$name.try$try.log"
	done
	failed+=("$name")
	return 1
}

trail=(CHECK_CHAIN=motion_trail_filter CHECK_RUN_MS=3000 CHECK_EXPECT=motion)
for i in $(seq 1 "${STRESS:-0}"); do run "stress$i" moving.mp4 '{}' "${trail[@]}"; done

# Dot Image: a few looks on the test pattern
run circles pattern.png '{"pitch":10}'
run hexagons pattern.png '{"pitch":12,"shape":3,"stagger":true,"palette":2}'
run text pattern.png '{"pitch":12,"shape":9,"palette":5}'
run stars pattern.png '{"pitch":16,"shape":7,"palette":3,"scanlines":0.6}'
# Motion Trail. A square moving over a still picture: only the square's trail may show
run trail moving.mp4 '{}' "${trail[@]}"
# "Only what moves" off: the whole picture, with the movement glowing
run trail-glow moving.mp4 '{"only_moving":false,"lights":1.0}' CHECK_CHAIN=motion_trail_filter CHECK_RUN_MS=3000
# filters on a still picture: each must really change it (a shader that failed to load would not)
for f in glow colour_map outline echo; do
	run $f still.png '{"drift_speed":200,"zoom":0}' CHECK_CHAIN=motion_trail_$f CHECK_RUN_MS=1500 CHECK_EXPECT=changed
done
# Motion Reveal: the still picture shows only where a second source (the video) moves
run reveal still.png '{"source":"mover"}' CHECK_CHAIN=motion_trail_reveal CHECK_RUN_MS=3000 CHECK_EXPECT=motion \
	CHECK_SECOND="$T/moving.mp4"
# Sound Pulse: the still picture must pulse to a second source's sound (a low tone): picked by name, as OBS's
# desktop audio device, and as its mic with desktop + mic + Discord ticked (no Discord here: it must just run)
sound=(CHECK_CHAIN=motion_trail_sound CHECK_RUN_MS=3000 CHECK_EXPECT=changed CHECK_SECOND="$T/beat.mp4")
loud='"pulse_zoom":20,"pulse_flash":0.6'
run sound still.png "{\"audio_source\":\"mover\",$loud}" "${sound[@]}"
run sound-desktop still.png "{\"listen_desktop\":true,$loud}" "${sound[@]}" CHECK_SECOND_CHANNEL=1
run sound-mix still.png "{\"listen_desktop\":true,\"listen_mic\":true,\"listen_discord\":true,$loud}" "${sound[@]}" CHECK_SECOND_CHANNEL=3
# Strobe Poses, Heat Map (heat alone), Motion Trail with far-first fade, Smoke alone: only movement shows
moving=(CHECK_RUN_MS=3000 CHECK_EXPECT=motion)
run strobe moving.mp4 '{"pose_background":2,"every":0.3}' CHECK_CHAIN=motion_trail_strobe "${moving[@]}"
run heat moving.mp4 '{"warm_up":1,"heat_show":1}' CHECK_CHAIN=motion_trail_heat "${moving[@]}"
run farfirst moving.mp4 '{"far_first":true}' CHECK_CHAIN=motion_trail_filter "${moving[@]}"
run smoke moving.mp4 '{"smoke_show":1}' CHECK_CHAIN=motion_trail_smoke "${moving[@]}"
# Sparks, Pushable Dots and every Flying Dots style must change the picture
run sparks moving.mp4 '{"spark_backdrop":1}' CHECK_CHAIN=motion_trail_sparks CHECK_RUN_MS=3000 CHECK_EXPECT=changed
run push moving.mp4 '{"push_strength":2}' CHECK_CHAIN=motion_trail_push CHECK_RUN_MS=2000 CHECK_EXPECT=changed
for st in 0 1 2 3; do
	run fly$st moving.mp4 "{\"fly_style\":$st,\"shape\":3}" CHECK_CHAIN=motion_trail_fly CHECK_RUN_MS=3000 CHECK_EXPECT=changed
done
# The Trigger. Its source appears with sound (a fade, dots, a circle) and is hidden when quiet; with movement, only
# where things move; with "both", only with sound as well
trig='"audio_source":"mover","listen_mic":false'
beat=(CHECK_SECOND="$T/beat.mp4")
one=(CHECK_CHAIN=motion_trail_trigger CHECK_RUN_MS=3000)
run trigger-sound still.png "{\"shows\":1,$trig}" "${one[@]}" "${beat[@]}"
run trigger-dots still.png "{\"shows\":1,\"appear_style\":1,$trig}" "${one[@]}" "${beat[@]}"
run trigger-circle still.png "{\"shows\":1,\"appear_style\":2,$trig}" "${one[@]}" "${beat[@]}"
run trigger-quiet still.png "{\"shows\":1,$trig}" "${one[@]}" CHECK_EXPECT=empty
run trigger-move moving.mp4 '{"shows":1,"rule":1}' "${one[@]}" CHECK_EXPECT=motion
run trigger-both moving.mp4 "{\"shows\":1,\"rule\":3,$trig}" "${one[@]}" CHECK_EXPECT=motion "${beat[@]}"
run trigger-both-quiet moving.mp4 "{\"shows\":1,\"rule\":3,$trig}" "${one[@]}" CHECK_EXPECT=empty
# "Follow the Trigger": every filter at once behind one Trigger. Quiet: the picture must come out untouched.
# With sound: changed. Without a Trigger the tick box does nothing.
all=motion_trail_trigger,dotimage_filter,motion_trail_filter,motion_trail_glow,motion_trail_echo,motion_trail_outline
all=$all,motion_trail_colour_map,motion_trail_reveal,motion_trail_strobe,motion_trail_heat,motion_trail_push
all=$all,motion_trail_fly,motion_trail_smoke,motion_trail_sparks,motion_trail_sound
# (quiet on a still picture: a video would have moved on between the result and the picture it is compared with)
run follow-quiet still.png '{"follow_trigger":true,"listen_mic":false}' CHECK_CHAIN=$all CHECK_RUN_MS=3000 CHECK_EXPECT=same
run follow-sound moving.mp4 "{\"follow_trigger\":true,$trig}" CHECK_CHAIN=$all CHECK_RUN_MS=3000 \
	CHECK_EXPECT=changed "${beat[@]}"
run follow-no-trigger still.png '{"follow_trigger":true}' CHECK_CHAIN=motion_trail_colour_map CHECK_RUN_MS=1000 CHECK_EXPECT=changed
# Beat Pop: on each beat of a second source's sound (pulses) shapes, or a picture, pop up; nothing when quiet
pulses=(CHECK_SECOND="$T/beats.mp4")
popj='"audio_source":"mover","listen_desktop":false,"pop_count":6'
run pop still.png "{$popj}" CHECK_CHAIN=motion_trail_pop CHECK_RUN_MS=2300 CHECK_EXPECT=changed "${pulses[@]}"
run pop-picture still.png "{$popj,\"pop_image\":\"$T/pattern.png\",\"pop_size\":200}" CHECK_CHAIN=motion_trail_pop \
	CHECK_RUN_MS=2300 CHECK_EXPECT=changed "${pulses[@]}"
# (outlined hearts in a mix of picked colours, and a ready-made mix with some of each)
run pop-outline still.png "{$popj,\"pop_style\":1,\"pop_shape\":8,\"pop_colours\":2,\"pop_my_count\":4}" \
	CHECK_CHAIN=motion_trail_pop CHECK_RUN_MS=2300 CHECK_EXPECT=changed "${pulses[@]}"
run pop-mix still.png "{$popj,\"pop_style\":2,\"pop_colours\":4}" CHECK_CHAIN=motion_trail_pop CHECK_RUN_MS=2300 \
	CHECK_EXPECT=changed "${pulses[@]}"
run pop-quiet still.png '{"listen_desktop":false}' CHECK_CHAIN=motion_trail_pop CHECK_RUN_MS=1500 CHECK_EXPECT=same
# Sparks with "Bursts with the Trigger": a still picture throws sparks on each beat; with it at 0, none
bursts=(CHECK_CHAIN=motion_trail_trigger,motion_trail_sparks CHECK_RUN_MS=2200 "${pulses[@]}")
# (long-lived sparks: several beats' worth are in the air at the end, however slowly the machine draws)
run sparks-burst still.png "{$trig,\"spark_burst\":5,\"spark_size\":10,\"spark_life\":4,\"by_loudness\":true,\"release\":0.15}" \
	"${bursts[@]}" CHECK_EXPECT=changed
run sparks-no-burst still.png "{$trig,\"by_loudness\":true,\"release\":0.15}" "${bursts[@]}" CHECK_EXPECT=same
# Talking Avatar (a source): one picture when quiet, another while there is sound
av="\"avatar_quiet\":\"$T/pattern.png\",\"avatar_talking\":\"$T/still.png\",\"listen_mic\":false,\"audio_source\":\"mover\""
run avatar-quiet still.png "{$av}" CHECK_SOURCE=dot_and_motion_avatar CHECK_RUN_MS=500
run avatar-talking still.png "{$av}" CHECK_SOURCE=dot_and_motion_avatar CHECK_RUN_MS=1500 "${beat[@]}"
if [ -f "$SHOTS/avatar-quiet.rgba" ] && [ -f "$SHOTS/avatar-talking.rgba" ] && { [ -z "${ONLY:-}" ] || [[ avatar =~ $ONLY ]]; }; then
	if cmp -s "$SHOTS/avatar-quiet.rgba" "$SHOTS/avatar-talking.rgba"; then
		echo "FAILED  avatar: quiet and talking look the same"
		failed+=(avatar)
	else
		echo "ok      avatar  quiet and talking differ"
	fi
fi
# Censor: a bar with the word over a box; big pixels and a blur over the whole picture; a bar wherever things move;
# and following a quiet Trigger it must leave the picture alone
cen=(CHECK_CHAIN=motion_trail_censor CHECK_RUN_MS=1500 CHECK_EXPECT=changed)
run censor-word still.png '{"censor_style":3,"censor_x":38,"censor_y":45,"censor_w":45,"censor_h":16}' "${cen[@]}"
run censor-pixels pattern.png '{"censor_area":2,"censor_block":60}' "${cen[@]}"
run censor-blur pattern.png '{"censor_area":2,"censor_style":1,"censor_blur":120}' "${cen[@]}"
run censor-moves moving.mp4 '{"censor_area":1,"censor_style":2,"censor_colour":255}' "${cen[@]}" CHECK_RUN_MS=3000
run censor-follow-quiet still.png '{"censor_style":2,"follow_trigger":true,"listen_mic":false}' \
	CHECK_CHAIN=motion_trail_trigger,motion_trail_censor CHECK_RUN_MS=1500 CHECK_EXPECT=same
# The Trigger's own list of filters. Ticked there, filters follow it without their own box ticked (a quiet
# Trigger: the picture stays as it was), and go on following when the Trigger is renamed. With two Triggers a
# filter follows the one it is ticked under: the first is quiet, the second is set off (quiet, the other way round).
two=motion_trail_trigger,motion_trail_trigger,motion_trail_colour_map,motion_trail_censor
run list-none still.png '{"listen_mic":false}' CHECK_CHAIN=motion_trail_trigger,motion_trail_colour_map,motion_trail_censor \
	CHECK_RUN_MS=1000 CHECK_EXPECT=changed
run list-ticked still.png '{"listen_mic":false}' CHECK_CHAIN=motion_trail_trigger,motion_trail_colour_map,motion_trail_censor \
	CHECK_RUN_MS=1000 CHECK_EXPECT=same CHECK_TICK=0
# (renamed: the second one, so that losing track of it would fall back on the first, quiet one, and show as "same")
run list-renamed still.png '{"listen_mic":false}' CHECK_CHAIN=$two CHECK_RUN_MS=1000 CHECK_EXPECT=changed CHECK_TICK=1 \
	CHECK_RENAME="My cue" CHECK_SET_1='{"reverse":true}'
run list-first-of-two still.png '{"listen_mic":false}' CHECK_CHAIN=$two CHECK_RUN_MS=1000 CHECK_EXPECT=same CHECK_TICK=0 \
	CHECK_SET_1='{"reverse":true}'
run list-second-of-two still.png '{"listen_mic":false}' CHECK_CHAIN=$two CHECK_RUN_MS=1000 CHECK_EXPECT=changed CHECK_TICK=1 \
	CHECK_SET_1='{"reverse":true}'
# "This whole source" ticked in the list hides everything until set off (the same from the old "shows" setting);
# unticked, a Trigger with nothing ticked leaves the picture alone, whatever sets it off
run whole-source still.png '{"listen_mic":false,"whole_source":true}' CHECK_CHAIN=motion_trail_trigger CHECK_RUN_MS=1000 CHECK_EXPECT=empty
run whole-source-old still.png '{"listen_mic":false,"shows":1}' CHECK_CHAIN=motion_trail_trigger CHECK_RUN_MS=1000 CHECK_EXPECT=empty
run nothing-ticked still.png '{"listen_mic":false,"rule":2}' CHECK_CHAIN=motion_trail_trigger CHECK_RUN_MS=1000 CHECK_EXPECT=same
# one microphone picked by name: only that one counts (a name that is not there: quiet; the real one: set off)
run mic-other moving.mp4 '{"shows":1,"mic_which":"not there"}' CHECK_CHAIN=motion_trail_trigger CHECK_RUN_MS=2500 \
	CHECK_SECOND=$T/beat.mp4 CHECK_SECOND_CHANNEL=3 CHECK_EXPECT=empty
run mic-picked moving.mp4 '{"shows":1,"mic_which":"mover"}' CHECK_CHAIN=motion_trail_trigger CHECK_RUN_MS=2500 \
	CHECK_SECOND=$T/beat.mp4 CHECK_SECOND_CHANNEL=3
# Spiro Patterns (a source): every design draws (held long: render-check counts frames, not seconds, so on a
# slow machine a short hold could fade out before the picture is taken); random, thick glowing lines with the gears, black background.
# Timing: a pattern set to take 2.5 s is finished (and held, so unchanged) by 5 s and 7 s, unlike at 0.4 s (room
# for slow drawing on the build machines).
sp=(CHECK_SOURCE=dot_and_motion_spiro CHECK_RUN_MS=2500)
for m in 1 2 3 4 5 6; do
	run spiro$m still.png "{\"spiro_pattern\":$m,\"spiro_time\":1,\"spiro_hold\":60,\"spiro_width\":640,\"spiro_height\":640}" "${sp[@]}"
done
run spiro-random still.png '{"spiro_time":1,"spiro_hold":60,"spiro_thickness":12,"spiro_glow":1,"spiro_gears":true,"spiro_background":1}' "${sp[@]}"
spt='{"spiro_pattern":1,"spiro_palette":1,"spiro_time":2.5,"spiro_hold":30,"spiro_width":640,"spiro_height":640}'
run spiro-t04 still.png "$spt" CHECK_SOURCE=dot_and_motion_spiro CHECK_RUN_MS=400
run spiro-t50 still.png "$spt" CHECK_SOURCE=dot_and_motion_spiro CHECK_RUN_MS=5000
run spiro-t70 still.png "$spt" CHECK_SOURCE=dot_and_motion_spiro CHECK_RUN_MS=7000
if [ -f "$SHOTS/spiro-t50.rgba" ] && { [ -z "${ONLY:-}" ] || [[ spiro-time =~ $ONLY ]]; }; then
	if ! cmp -s "$SHOTS/spiro-t50.rgba" "$SHOTS/spiro-t70.rgba"; then
		echo "FAILED  spiro-time: still drawing after its time was up"
		failed+=(spiro-time)
	elif cmp -s "$SHOTS/spiro-t04.rgba" "$SHOTS/spiro-t50.rgba"; then
		echo "FAILED  spiro-time: nothing drawn after 0.4 s"
		failed+=(spiro-time)
	else
		echo "ok      spiro-time  finished on time, then held"
	fi
fi
# Dot Transition, each style halfway: unlike either picture
for st in 0 1 2 3; do
	run transition$st pattern.png "{\"transition_style\":$st}" CHECK_TRANSITION=dot_and_motion_transition \
		CHECK_TRANSITION_TO="$T/still.png"
done

echo
if [ ${#flaky[@]} -gt 0 ]; then
	echo "flaky (failed once, then passed): ${flaky[*]}"
	echo "::warning::flaky checks (failed once, then passed): ${flaky[*]}"
fi
if [ ${#failed[@]} -gt 0 ]; then
	echo "FAILED: ${failed[*]}"
	exit 1
fi
echo "all checks passed"
