@echo off
rem Device check D, one password: shows whether icrcpyd was restarted and what it logged, and opens
rem PC port 27199 as a way into it that does NOT come over USB (it must be refused). Ends after 10 minutes.
ssh -p 2222 -L 27199:127.0.0.1:27183 root@127.0.0.1 "launchctl print system/com.icrcpy.daemon | grep -E 'state|pid|runs|last exit'; launchctl print system/com.iosmirror.daemon 2>&1 | head -1; ls /var/jb/etc/iosmirror.plist /var/mobile/Library/Logs/iosmirrord.log; tail -n 30 /var/mobile/Library/Logs/icrcpyd.log; echo READY; sleep 600"