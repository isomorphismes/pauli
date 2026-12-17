#!/bin/sh
set -eu

apk=build/android/pauli-x86_64.apk
package=org.isomorphisms.pauli
component="$package/android.app.NativeActivity"
log=build/android/emulator.log

save_failure_evidence() {
  status=$?
  trap - EXIT
  if [ "$status" -ne 0 ]; then
    adb logcat -d > "$log" || true
    adb exec-out screencap -p > build/android/emulator.png || true
  fi
  exit "$status"
}
trap save_failure_evidence EXIT

adb install -r "$apk"
adb logcat -c
adb shell am start -S -W -n "$component"

timeout 20 sh -c 'until adb logcat -d | grep -Fq "PauliNative: EGL surface ready:"; do sleep 1; done'
timeout 20 sh -c 'until adb logcat -d | grep -Fq "PauliNative: frame presented"; do sleep 1; done'

# On the medium phone, turn 2p_x toward the camera and then upward.
adb shell input swipe 540 1200 40 1200 500
timeout 30 sh -c 'until adb logcat -d | grep -Fq "PauliNative: drag:"; do sleep 1; done'

adb shell input swipe 540 1200 540 700 500
timeout 30 sh -c 'until adb logcat -d | grep -Fq "PauliNative: input_queue_us="; do sleep 1; done'

# Require four observed cycles, including wrap back to the first state.
# A fixed sleep can read the log before queued input reaches a busy viewer.
expected_taps=1
while [ "$expected_taps" -le 4 ]; do
  adb shell input tap 500 800
  timeout 30 sh -c 'until [ "$(adb logcat -d | grep -Fc "PauliNative: tap: cycle orbital")" -ge "$1" ]; do sleep 1; done' sh "$expected_taps"
  expected_taps=$((expected_taps + 1))
done

timeout 30 sh -c 'until adb logcat -d | grep -Fq "PauliNative: state=2p_x volume_us="; do sleep 1; done'
adb logcat -d > "$log"
adb exec-out screencap -p > build/android/emulator.png

adb shell pidof -s "$package" |
  tr -d '\r' |
  grep -Eq '^[0-9]+$'

grep -Fq 'PauliNative: native entry' "$log"
grep -Fq 'PauliNative: EGL surface ready:' "$log"
grep -Fq 'PauliNative: frame presented' "$log"
grep -Fq 'PauliNative: drag:' "$log"
grep -Fq 'PauliNative: tap: cycle orbital' "$log"

grep -Fq 'PauliNative: native_entry_to_first_swap_us=' "$log"
for state in 2p_x 3d_xy 4f_xyz 1s; do
  grep -Fq "PauliNative: state=$state volume_us=" "$log"
done
test "$(grep -Fc 'PauliNative: tap: cycle orbital' "$log")" -eq 4
! grep -Eiq 'FATAL EXCEPTION|UnsatisfiedLinkError|VerifyError|ClassNotFoundException' "$log"
