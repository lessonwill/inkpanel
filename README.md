# InkPanel for Kindle Paperwhite 3

Kindle 触摸看板，显示时间、南山天气、指数、Google 日历、Codex 用量和 NAS 状态。支持墨水屏局部刷新、电池供电时 RTC 整分钟唤醒、原生电源键和低电量退出。

## Kindle

设备需要已有的 KUAL 和 /mnt/us/libkh/bin/fbink。将 kindle-lvgl/extensions/InkPanel 目录放到 Kindle 的 /mnt/us/extensions，再将 kindle-lvgl 下的 inkpanel、fetch.sh、agenda-tall.bin 复制到该目录。脚本应具备可执行权限。手动放入以下配对配置后，从 KUAL 启动 InkPanel。

- nas-url.conf 写入一行 HTTPS 地址，例如 https://192.0.2.10:8765/api/codex。
- nas.pem 放入用于验证服务端的证书。服务端证书须包含所用地址的 SAN。
- panel.key 放入 64 位小写十六进制配对密钥。

预编译文件适用于已验证的 Paperwhite 3 竖屏配置。重新构建需 Python 3 和 Zig 0.13.0，在 kindle-lvgl 运行 python build.py。也可用环境变量 ZIG 指定 Zig 路径。仓库包含 LVGL 源码、已生成字体数据与相应许可证。重新生成字体需自行取得 Noto Sans SC 可变字体，命名为 Noto.ttf，并安装 Pillow。

## NAS

在 nas-codex 中设置 INK_NAS_IP 为 NAS 局域网地址。需要代理时可设置 INK_HTTP_PROXY。创建名为 inkpanel_tls 的外部 Docker 卷并放入 cert.pem、key.pem 和 key.sha256。key.sha256 是 panel.key 中 64 个字符的 SHA-256 十六进制，计算时不包括换行。容器的 node 用户需要可读权限。保持私钥和配对配置仅限设备和 NAS 使用。

运行 docker compose up -d --build。通过 docker compose exec usage codex login --device-auth 授权自己的 Codex 账户。可选的 Google 日历只读订阅网址在容器中保存为 /home/node/.codex/calendar.url，限制为服务用户可读。不要提交认证文件。可在 nas-codex 下运行 node test-agenda.mjs 和 node test-resets.mjs。

设备与 NAS 的实际配置、证书、凭据、采集缓存和个人数据均在仓库外另行配置。