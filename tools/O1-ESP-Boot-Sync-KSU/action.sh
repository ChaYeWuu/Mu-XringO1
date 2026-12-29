#!/system/bin/sh
# KernelSU Manager 操作按钮：同步当前槽位 boot 到 ESP；若存在 Windows 固件提取请求则一并提取
MODDIR="${0%/*}"
RC=0
sh "$MODDIR/sync_boot.sh" || RC=$?
if sh "$MODDIR/sync_firmware.sh" has-request >/dev/null 2>&1; then
  echo ""
  echo "[O1-ACTION] 检测到 Windows 驱动更新固件提取请求，自动执行提取..."
  sh "$MODDIR/sync_firmware.sh" extract || RC=$?
fi
exit $RC
