# Tuvia

<p align="center">
  <img src="./imgs/logo.png" width="200">
</p>
<p align="center">
  <img src="./imgs/screenshot.png" width="62%">
  <img src="./imgs/shorts.png" width="20%">
</p>




Tuvia 使用 Vita 系統內建的 PAF 介面框架(ScePaf)開發，並透過 Vita 的硬體解碼器播放影片，旨在重現真實、易用的Vita體驗。

## 一些特色

- PAF介面：觸控、按鍵、捲動和音效都和 Vita 系統 App 一致。
- Shorts：可以切換成直式全螢幕觀看，上下滑動切換影片，比照官方的樣子，點一下暫停，連點兩下按讚
- 硬體解碼：最高 720p，直播與首播也能看，支援倒轉DVR。
- 登入帳號：在另一台裝置輸入代碼或掃QR Code即可登入，可以看個人化的首頁、訂閱、按讚、訂閱頻道和觀看記錄。
- 離線下載播放：把影片存在本機，也能在離線時在Tuvia裡看 **(注意，在設定刪除資料同樣也會刪除下載影片!!)**
- 播放控制：畫質可選 144p～720p，速度可選 0.5×～2×
- LiveArea 捷徑：在 LiveArea 直接點 Shorts、搜尋、訂閱或個人頁，就會開到對應的頁面。

## 需求

- 一台破解過的PS Vita
- 網路

## 安裝

1. 從Releases下載 `Tuvia.vpk`。
2. 用 VitaShell 或其他安裝工具安裝。
3. 從主畫面打開 Tuvia。

安裝後，設定、登入資料、本機的觀看記錄和下載影片，都會存在 `ux0:data/Tuvia/`

## 已知限制

-不支援有 DRM 的內容、發表留言、上傳影片等等功能
-Emoji以及一些語言因受限於PS Vita韌體限制無法顯示

## 致謝

**Tuvia 是從 ViTube 分支出來的。** ViTube 由shorelight82開發：
https://github.com/shorelight82/vitube-vpk

Tuvia 還有使用跟參考了VitaWave、wiliwili、FFmpeg、libcurl等等的專案代碼或實作，詳細看[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)

### 素材
大部分的圖示、素材、LiveArea 和 App 圖示都是我本人使用MediBang Paint繪製的，完全沒有AI繪圖，其餘的圖示皆來自PS Vita韌體


## 建置

建置需要 [VitaSDK](https://vitasdk.org)、CMake 3.16 以上、Python 3。

```sh
export VITASDK=/path/to/vitasdk

# 1. 建置內附的相依套件（只需要做一次）
cd external/vita-hw-decoder && ./tools/build-ffmpeg.sh && cd -
cd external/vita-https      && ./tools/build-curl-mbedtls.sh && cd -

# 2. 準備 PAF 並建置
python tools/bootstrap_paf.py --probe --sdk "$VITASDK"
cmake -S . -B build/paf-probe -G Ninja
cmake --build build/paf-probe
```

產生的安裝檔在 `build/paf-probe/Tuvia.vpk`。Windows 可以直接執行 `tools/build_paf_probe.ps1`。架構與細節請參考 

## 授權

Tuvia 以 **GPL-3.0-only** 授權發布，詳見 [`LICENSE`](LICENSE)。第三方元件及其授權列在 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)。

## AI提醒
此專案使用Vibe coding開發，感謝Claude Opus 5.5、GPT 6.1 Sol 、GPT 6.2 Sol、GPT 6 Astra 的幫助