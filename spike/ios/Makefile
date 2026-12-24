TARGET := iphone:clang:latest:15.0
ARCHS := arm64
THEOS_PACKAGE_SCHEME := rootless

include $(THEOS)/makefiles/common.mk

TOOL_NAME := iosspike
iosspike_FILES := main.m
iosspike_CFLAGS := -fobjc-arc
iosspike_FRAMEWORKS := Foundation QuartzCore CoreMedia CoreVideo VideoToolbox IOSurface IOKit
iosspike_CODESIGN_FLAGS := -Sentitlements.plist

include $(THEOS_MAKE_PATH)/tool.mk
