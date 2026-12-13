# Helwan Linux Maze  🎮

**Helwan Linux Maze** is a fast-paced, terminal-inspired graphical puzzle game built with C and GTK-3.0. Originally developed by Saeed Badreldin, it serves as the official built-in game for Helwan Linux, an Arch-based distribution designed for education and development.

---

## 🕹️ User Guide: How to Play

### 🎯 Objective
Cross the maze and reach the glowing **exit portal** before the timer runs out. **50 campaign levels** in **10 themed worlds**, plus an **Endless mode** that never stops getting harder.

### 🎮 Controls
* **Arrow Keys / WASD** → Move (hold to run smoothly)
* **Space** → Plant a bomb (Level 9+)
* **P / Esc** → Pause · **M** → Mute · **Enter** → Confirm / next level

### ⚙️ Features
* **10 worlds**: Neon Grid, Emerald Caves, Crimson Forge, Frozen Halls, Sand Tombs, Void Rift, Toxic Swamp, Cyber City, Storm Peak, Helwan Core
* **4 enemy types**: Chaser (BFS), Wanderer, Phantom (moves through walls), Hunter (fast)
* **Keys & Doors**, **Lives (♥)**, **Traps**, **Bombs**
* **Power-ups**: Shield (kills enemies), Freeze, Vision (reveals the map), Heart
* **Fog of war** from World 2 with map memory
* **Star ratings** (1–3) per level, level select screen, auto demo
* **Progress saved** to `~/.config/helwan-maze/save.txt`

---

## 🛠️ Developer Guide: Join the Project

As Helwan Linux is an open-source project focused on development and education, we welcome contributors to help improve this game or the distribution itself.

### 📦 Prerequisites

To compile the game on Helwan Linux (or any Arch-based system), ensure you have the following installed:

* gcc (GNU Compiler Collection)
* gtk3 (GTK+ 3 development libraries)
* pkg-config

### ⚡ Compilation

You can compile the source code using the following command in your terminal:

```bash
gcc -O2 main.c -o hel-maze `pkg-config --cflags --libs gtk+-3.0` -lm
```

### 🤝 Contribution Areas

We are looking for help in the following areas:

* **AI Improvement** → Enhancing the enemy's pathfinding algorithms (currently basic DFS/Random tracking)
* **Theming** → Adding support for custom GTK themes matching:

  * Home (GNOME)
  * Edu (Xfce)
  * Dev (Cinnamon)
* **Features** → Implementing a High Score system saved to:

```
/home/$USER/.config/helwan-maze/
```

* **Localization** → Translating the UI into other languages while maintaining English as the primary technical standard

---

## 📜 Project Philosophy

All contributions should follow the professional standards of the Helwan Linux project. We prioritize clean, direct code and global-standard technical implementations.

---

## 📜 License

This project is licensed under the **MIT License**.

```
MIT License

Copyright (c) 2026 Saeed Badreldin

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

---

## 👨‍💻 Credits

* **Developed by:** Saeed Badreldin
* **Part of:** Helwan Linux OS Project
* **Website:** [helwan-linux.org](https://helwan-linux.github.io/helwanlinux/index.html)
