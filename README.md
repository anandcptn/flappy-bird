# Flappy Bird — Native Android (C++ / OpenGL ES 2)

Pure C++ game engine with OpenGL ES 2 rendering, JNI bridge to Android.

---

## Build in GitHub Codespaces (free, no PC needed)

### Step 1 — Upload to GitHub
1. Go to **github.com** → **New repository** → name it `flappy-bird` → Create
2. On the repo page tap **"uploading an existing file"**
3. Drag and drop ALL the files from this zip (keep the folder structure)
4. Commit

### Step 2 — Open Codespaces
1. On your repo page tap the green **`<> Code`** button
2. Tap **Codespaces** → **Create codespace on main**
3. Wait ~30 seconds for it to open (it's a full Linux VM in your browser)

### Step 3 — Build
In the Codespaces terminal, run:
```bash
chmod +x setup.sh && ./setup.sh
```
This installs Java, Android SDK, NDK and builds the APK automatically (~5 min first time).

### Step 4 — Get the APK
- In the left file panel find: `app/build/outputs/apk/release/app-release.apk`
- Right-click → **Download**
- Transfer to your Android phone (Google Drive, email, etc.)
- On your phone: enable **Install unknown apps** for your browser/files app
- Tap the APK to install

---

## What's inside

| File | Purpose |
|------|---------|
| `app/src/main/cpp/game.cpp` | **All game logic + rendering in C++** |
| `app/src/main/java/.../GameView.java` | Android SurfaceView + JNI bridge |
| `app/src/main/java/.../MainActivity.java` | Minimal Activity |
| `CMakeLists.txt` | NDK build config |
| `app/build.gradle` | Gradle + NDK settings |
| `setup.sh` | One-command build script |

## Controls
- **Tap** anywhere to flap
- **Tap** on game over screen to restart
