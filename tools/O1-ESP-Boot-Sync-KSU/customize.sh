#!/system/bin/sh
SKIPUNZIP=0

ui_print "========================================"
ui_print "  O1 多系统助手 · Boot & 固件同步 (KSU)"
ui_print "========================================"

set_perm "$MODPATH/sync_boot.sh" 0 0 0755
set_perm "$MODPATH/sync_firmware.sh" 0 0 0755
set_perm "$MODPATH/action.sh" 0 0 0755
set_perm "$MODPATH/system/bin/o1-sync-boot" 0 0 0755
set_perm "$MODPATH/system/bin/o1-sync-firmware" 0 0 0755
if [ -d "$MODPATH/webroot" ]; then
  set_perm_recursive "$MODPATH/webroot" 0 0 0755 0644
fi

ui_print "- 正在自动识别当前槽位并同步 boot 到 ESP..."
if sh "$MODPATH/sync_boot.sh"; then
  ui_print "- 首次同步完成！"
else
  ui_print "! 首次自动同步失败（可能当前槽位为 UEFI 或未找到 ESP）"
  ui_print "! 安装将继续保留，后续可打开本模块 WebUI、点击「操作」按钮或运行 o1-sync-boot / o1-sync-firmware。"
fi
