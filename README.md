# GitHub Widget (Qt 6 / C++)

A frameless desktop widget that shows your GitHub stats at a glance.

## Features
- Profile: avatar, name, bio
- Six stat cards with a count-up animation: repos, total stars, total forks, followers, following, contributions in the past year
- Repo breakdown: public / private / fork / original / archived
- Contribution heatmap for the past year (hover a cell to see the date and count), current and longest streak, most active day
- Commit / PR / Issue / Code Review counts
- Language distribution (by primary language of non-fork repos)
- Top 5 repos with toggle between **Stars** and **Most Recently Active** (shows relative push time); click a row to open it in the browser
- Refreshes automatically every 10 minutes; drag anywhere to move; remembers its position; optional always-on-top; menu bar icon

## Token
Looked up in this order:
1. Environment variable `GITHUB_TOKEN` / `GH_TOKEN`
2. A token saved from "Set Token…" in the right-click menu
3. `gh auth token` (GitHub CLI login)

## Build
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qt
cmake --build build -j8
open build/GitHubWidget.app
```

Standalone app (bundles the Qt libraries): `macdeployqt build/GitHubWidget.app`

Snapshot for debugging: `./build/GitHubWidget.app/Contents/MacOS/GitHubWidget --snapshot out.png`
