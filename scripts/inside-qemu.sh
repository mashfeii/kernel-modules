#!/bin/sh

case ":$PATH:" in
    *:/usr/local/bin:*) ;;
    *) PATH=/usr/local/bin:$PATH ;;
esac

if ! command -v kernel_stack >/dev/null 2>&1; then
    echo "ERROR: kernel_stack not found in PATH=$PATH"
    echo "ls /usr/local/bin:"; ls -l /usr/local/bin 2>/dev/null
    return 1 2>/dev/null || exit 1
fi
echo "Using CLI: $(command -v kernel_stack)"

echo "==> insmod-dmesg"
if [ -e /sys/module/int_stack ]; then
    echo "module already loaded; reloading"
    rmmod int_stack 2>/dev/null
fi
insmod /root/int_stack.ko
dmesg | tail -3
ls -l /dev/int_stack
echo

echo "==> cli-set-size-push-pop  (slide example, column 1)"
$KS set-size 2
$KS push 1
$KS push 2
$KS push 3
$KS pop
$KS pop
$KS pop
echo

echo "==> cli-unwind  (slide example, column 2)"
$KS set-size 3
$KS push 1
$KS push 2
$KS push 3
$KS unwind
echo

echo "==> cli-errors  (slide example, column 3)"
$KS set-size 0
$KS set-size -1
$KS set-size 2
$KS push 1
$KS push 2
$KS push 3
echo "exit code from previous push: $?  (expected 222 = -ERANGE mod 256)"
echo

echo "==> concurrency  (200x push || 200x pop, dmesg should remain clean)"
$KS set-size 256
( i=0; while [ $i -lt 200 ]; do $KS push $i  >/dev/null 2>&1; i=$((i+1)); done ) &
( i=0; while [ $i -lt 200 ]; do $KS pop      >/dev/null 2>&1; i=$((i+1)); done ) &
wait
dmesg | tail -3
echo "no oops/warning above => locking is sound"
echo

echo "==> rmmod"
rmmod int_stack 2>/dev/null && echo "module unloaded" || echo "rmmod failed (already gone?)"
dmesg | tail -3
