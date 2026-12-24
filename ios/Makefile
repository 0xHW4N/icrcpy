TARGET := iphone:clang:16.5:15.0
ARCHS := arm64
THEOS_PACKAGE_SCHEME := rootless

include $(THEOS)/makefiles/common.mk

TOOL_NAME := icrcpyd
icrcpyd_FILES := $(wildcard src/*.m) $(wildcard src/*.c) $(wildcard src/core/*.c)
icrcpyd_CFLAGS := -fobjc-arc -Wall -Wextra -Ishared -Isrc -Isrc/core
icrcpyd_FRAMEWORKS := Foundation UIKit QuartzCore CoreMedia CoreVideo VideoToolbox IOSurface IOKit
# The clipboard service wants to know who is asking.
icrcpyd_LDFLAGS := -Wl,-sectcreate,__TEXT,__info_plist,Info.plist
icrcpyd_INSTALL_PATH := /usr/libexec
icrcpyd_CODESIGN_FLAGS := -Sentitlements.plist

include $(THEOS_MAKE_PATH)/tool.mk