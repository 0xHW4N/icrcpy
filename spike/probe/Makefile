TARGET := iphone:clang:16.5:15.0
ARCHS := arm64
THEOS_PACKAGE_SCHEME := rootless

include $(THEOS)/makefiles/common.mk

TOOL_NAME := iosmirror-probe
iosmirror-probe_FILES := main.m
iosmirror-probe_CFLAGS := -fobjc-arc
iosmirror-probe_FRAMEWORKS := Foundation QuartzCore CoreMedia CoreVideo VideoToolbox IOSurface IOKit
iosmirror-probe_INSTALL_PATH := /usr/libexec
iosmirror-probe_CODESIGN_FLAGS := -Sentitlements.plist

include $(THEOS_MAKE_PATH)/tool.mk
