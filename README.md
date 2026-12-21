# 🚢 BattleShip3DS

🎮 **Platform:** Nintendo 3DS / 2DS | 💻 **Language:** C / citro2d | 📦 **Format:** `.cia`

**BattleShip3DS** is a Battleship game for the Nintendo 3DS featuring a **built-in HTTP web mirror server (`port 8080`)** and **live two-way chat**! Play solo against an AI bot or open your 3DS's local IP address in any PC/phone browser to see the board live and battle directly from your browser.

---

## ✨ Features

* **Built-In Web Mirror Server (`http://<3DS-IP>:8080`):** View the game live in any PC or smartphone browser and tap grid squares directly to fire at the 3DS fleet.
* **Live Two-Way Chat + AZERTY Keyboard:** Generates a random **`3DS_XXXX`** nickname on startup, includes a dedicated **Chat icon** with quick presets (`GG!`, `TOUCHE!`, `RATE!`, `REVANCHE?`), and a full built-in AZERTY touch keyboard.
* **Solo Mode (`VS BOT`):** Play offline anytime against a built-in AI opponent.
* **Custom Battleship Icon & Sonar Jingle** on the 3DS HOME Menu.
* Runs smoothly at **60 FPS** on both Old 3DS/2DS and New 3DS/2DS.

---

## 🎮 Controls

| Input | Action |
| :--- | :--- |
| **Touch Enemy Grid (8×8)** | Fire at the selected square on your turn |
| **CHAT Icon** (Touch) | Open quick chat presets or the built-in AZERTY keyboard |
| **REMATCH** (Touch) | Generate new ship placements and restart |
| **MENU** (Touch) | Return to mode selection (`VS BOT` or `VS PC`) |
| **Start** | Exit to HOME Menu |

---

## 🌐 How to Play From PC / Phone

1. Ensure your 3DS and PC/phone are connected to the same Wi-Fi network.
2. Launch **BattleShip3DS** and select **VS PC (WEB MIRROR)**.
3. Open the URL shown on the top screen (e.g., `http://192.168.1.25:8080`) in your browser to fire and chat in real time!

---

## 📥 Installation (Nintendo 3DS with Luma3DS)

### Option A: Wireless Install via QR Code (FBI)
1. Ensure your 3DS is connected to Wi-Fi and open **FBI**.
2. Go to **Remote Install** > **Scan QR Code**.
3. Scan the QR code below (or from the **[Releases](../../releases/latest)** page) and confirm installation:

![FBI QR Code](../../releases/download/latest/qr.png)

### Option B: Manual Install via SD Card
1. Go to the **[Releases](../../releases/latest)** page and download **`BattleShip3DS.cia`**.
2. Copy **`BattleShip3DS.cia`** to your 3DS SD card (e.g. inside the `cias/` folder).
3. Open **FBI** on your 3DS, navigate to `SD` > `cias/`, select **`BattleShip3DS.cia`**, and choose **Install and delete CIA**.

---

## 🛠️ Automated Cloud Build
Every commit automatically compiles the `.cia` file, custom Battleship icon & sonar jingle, and QR code using **GitHub Actions**, **devkitARM**, **citro2d**, **bannertool**, and **makerom**.
