#!/bin/sh
# Run on the iPhone as root: why is the probe not running?
P=/var/jb/usr/libexec/iosmirror-probe
L=/var/jb/Library/LaunchDaemons/com.iosmirror.probe.plist
echo "== files"; ls -la $P $L
echo "== launchd"; launchctl print system/com.iosmirror.probe 2>&1 | grep -Ei 'state|pid|exit|reason|runs|error|could not|path|username' | head -30
echo "== bootstrap"; launchctl bootstrap system $L; echo "result $?"
echo "== crash reports"
for f in $(ls -t /var/mobile/Library/Logs/CrashReporter/iosmirror-probe* /var/root/Library/Logs/CrashReporter/iosmirror-probe* 2>/dev/null | head -1); do
  echo "$f"; grep -aE '"(termination|exception|asi|lastExceptionBacktrace)"|symbol' "$f" | cut -c1-220 | head -40
done
echo "== direct run as root (4 s)"
$P & C=$!; sleep 4; kill $C 2>/dev/null && echo "was still running" || { wait $C; echo "ended with $?"; }
echo "== done"
