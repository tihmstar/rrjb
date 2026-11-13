#!/bin/bash
xcrun --sdk iphoneos clang main.c -arch armv7 -o rrjb_server -isysroot ~/SDK/iPhoneOS10.3.sdk/
ldid -S rrjb_server
