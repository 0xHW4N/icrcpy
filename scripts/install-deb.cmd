@echo off
rem Copies a package to the iPhone over USB and installs it. Asks for the root password once.
rem Needs: python spike\pc\usbmux.py 2222 22 (running)
ssh -p 2222 root@127.0.0.1 "cat > /var/jb/var/mobile/icrcpy.deb && dpkg -i /var/jb/var/mobile/icrcpy.deb; rm -f /var/jb/var/mobile/icrcpy.deb" < "%~1"
