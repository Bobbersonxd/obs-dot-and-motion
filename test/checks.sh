#!/usr/bin/env bash
# Every check, the same on Linux, macOS and Windows (Git Bash): draws with each filter through render-check,
# windowless and silent, and fails if a result is wrong.
#   test/checks.sh <render-check> <plugin file> <plugin data folder> [folder for the results]
# CHECK_CORE_BIN / CHECK_CORE_DATA / CHECK_GRAPHICS are passed on to render-check (see render_check.c).
# STRESS=n runs the Motion Trail check n more times first (to hunt a rare crash).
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
		grep -aq '^FAIL' "$SHOTS/$name.log" || { echo "  (no FAIL line: it crashed or was stopped; the log ends:)"; tail -5 "$SHOTS/$name.log"; }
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
