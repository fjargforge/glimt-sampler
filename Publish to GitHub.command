#!/bin/bash
# Двойной клик: выкладывает Glimt на GitHub (создаёт репозиторий или обновляет его)
# и по желанию выпускает релиз: сборка для Mac из папки output уходит в релиз отсюда,
# сборку для Windows GitHub сделает сам (.github/workflows/build.yml) и добавит туда же.
cd "$(dirname "$0")" || exit 1
REPO_NAME="glimt-sampler"
OLD_NAME="glimt"   # the first name: renamed on GitHub if it is still there

fail() { echo ""; echo "$1"; read -r -p "Нажми Enter, чтобы закрыть окно... "; exit 1; }

echo "=== Glimt: публикация на GitHub ==="

# --- git (входит в Xcode Command Line Tools) ---
if ! xcode-select -p >/dev/null 2>&1; then
    echo "Нужны Xcode Command Line Tools (в них есть git). Сейчас откроется установщик."
    xcode-select --install
    read -r -p "Когда установка закончится, нажми Enter... "
fi
command -v git >/dev/null 2>&1 || fail "git не найден."

# --- gh (GitHub CLI): установленный или своя копия в tools/ ---
GH="gh"
if ! command -v gh >/dev/null 2>&1; then
    GH="$PWD/tools/gh/bin/gh"
    if [ ! -x "$GH" ]; then
        GH_VER="2.63.0"
        if [ "$(uname -m)" = "arm64" ]; then ARCH="arm64"; else ARCH="amd64"; fi
        echo "Скачиваю GitHub CLI..."
        mkdir -p tools
        curl -L --fail --progress-bar -o tools/gh.zip \
            "https://github.com/cli/cli/releases/download/v$GH_VER/gh_${GH_VER}_macOS_${ARCH}.zip" || fail "Не удалось скачать GitHub CLI."
        rm -rf "tools/gh_${GH_VER}_macOS_${ARCH}" tools/gh
        unzip -q tools/gh.zip -d tools || fail "Не удалось распаковать GitHub CLI."
        mv "tools/gh_${GH_VER}_macOS_${ARCH}" tools/gh
        rm -f tools/gh.zip
    fi
fi

# --- вход в GitHub (один раз: откроется браузер, нужно ввести код из этого окна) ---
if ! "$GH" auth status >/dev/null 2>&1; then
    echo ""
    echo "Сейчас нужно один раз войти в GitHub."
    echo "Выбирай: GitHub.com -> HTTPS -> Login with a web browser,"
    echo "потом скопируй код из этого окна в открывшуюся страницу."
    echo ""
    "$GH" auth login --hostname github.com --git-protocol https --web || fail "Вход в GitHub не удался."
fi
"$GH" auth setup-git >/dev/null 2>&1

LOGIN="$("$GH" api user --jq .login 2>/dev/null)"
[ -n "$LOGIN" ] || fail "Не получилось узнать имя аккаунта GitHub."
read -r -p "Аккаунт или организация для репозитория [$LOGIN]: " OWNER
OWNER="${OWNER:-$LOGIN}"
FULL="$OWNER/$REPO_NAME"

# --- the repository used to be called "glimt": rename it (GitHub keeps the old links working) ---
if ! "$GH" repo view "$FULL" >/dev/null 2>&1 && "$GH" repo view "$OWNER/$OLD_NAME" >/dev/null 2>&1; then
    echo "Переименовываю $OWNER/$OLD_NAME в $FULL..."
    "$GH" repo rename "$REPO_NAME" --repo "$OWNER/$OLD_NAME" --yes || fail "Не удалось переименовать репозиторий."
fi

# the build for Windows is made on GitHub from .github/workflows/build.yml (a hidden folder)
[ -f .github/workflows/build.yml ] || echo "ВНИМАНИЕ: нет скрытой папки .github: без неё GitHub не соберёт версию для Windows. Распакуй zip целиком."

# --- подписи коммитов (только для этой папки) ---
git init -q 2>/dev/null
git config user.name >/dev/null 2>&1 || git config user.name "$LOGIN"
git config user.email >/dev/null 2>&1 || git config user.email "$LOGIN@users.noreply.github.com"
git symbolic-ref HEAD refs/heads/main 2>/dev/null

# --- лицензия AGPLv3 (нужна из-за JUCE): текст берётся у самого GitHub ---
if [ ! -f LICENSE ]; then
    "$GH" api licenses/agpl-3.0 --jq .body > LICENSE || fail "Не удалось получить текст лицензии."
fi

# --- репозиторий на GitHub уже есть? тогда эта папка встаёт поверх него ---
# (папку можно распаковывать заново из нового zip: история берётся с GitHub,
# а в коммит идёт ровно то, что лежит в папке сейчас)
EXISTS=0
if "$GH" repo view "$FULL" >/dev/null 2>&1; then
    EXISTS=1
    git remote remove origin >/dev/null 2>&1
    git remote add origin "https://github.com/$FULL.git"
    git fetch -q origin || fail "Не удалось получить репозиторий с GitHub."
    if git rev-parse -q --verify origin/main >/dev/null; then
        if ! git rev-parse -q --verify HEAD >/dev/null || ! git merge-base --is-ancestor origin/main HEAD; then
            git reset -q --soft origin/main
        fi
    fi
fi

# --- коммит ---
git add -A
if git diff --cached --quiet; then
    echo "Изменений с прошлой публикации нет."
else
    read -r -p "Что изменилось (коротко, можно пусто): " MSG
    git commit -q -m "${MSG:-Update}" || fail "Не удалось сделать коммит."
fi

# --- отправить или создать ---
if [ "$EXISTS" = 1 ]; then
    echo "Отправляю в $FULL..."
    git push -u origin main || fail "Не удалось отправить изменения."
else
    echo "Создаю репозиторий $FULL..."
    git remote remove origin >/dev/null 2>&1   # left from a repository that was deleted on GitHub
    "$GH" repo create "$FULL" --public --source . --remote origin --push \
        --description "Glimt: a simple four-slot sampler for ambient and dark ambient (VST3, macOS / Windows)" \
        || fail "Не удалось создать репозиторий."
fi

# --- релиз ---
VERSION="$(sed -n 's/^project(Glimt VERSION \([0-9.]*\)).*/\1/p' CMakeLists.txt)"
TAG="v$VERSION"
echo ""
if git ls-remote --tags origin "refs/tags/$TAG" | grep -q "$TAG"; then
    echo "Релиз $TAG уже есть (для нового подними версию в CMakeLists.txt: project(Glimt VERSION ...))."
else
    read -r -p "Выпустить релиз $TAG? (y/n): " ANS
    if [ "$ANS" = "y" ] || [ "$ANS" = "Y" ] || [ "$ANS" = "д" ]; then
        [ -d output/Glimt.vst3 ] || fail "Нет output/Glimt.vst3: сначала запусти Build Glimt.command."
        MACZIP="Glimt-$VERSION-macOS.zip"
        rm -f "$MACZIP"
        ditto -c -k --keepParent output/Glimt.vst3 "$MACZIP" || fail "Не удалось упаковать сборку для Mac."

        git tag -d "$TAG" >/dev/null 2>&1          # a local tag left from an earlier, deleted release
        git tag "$TAG" && git push origin "$TAG" || fail "Не удалось отправить тег $TAG."
        "$GH" release create "$TAG" "$MACZIP" --repo "$FULL" --title "Glimt $VERSION" --notes-file RELEASE_NOTES.md \
            || "$GH" release upload "$TAG" "$MACZIP" --repo "$FULL" --clobber \
            || fail "Не удалось создать релиз."
        rm -f "$MACZIP"
        echo "Релиз $TAG создан, сборка для Mac в нём."
    fi
fi

# --- сборка для Windows: есть ли она в релизе; если нет, запустить на GitHub и дождаться ---
if "$GH" release view "$TAG" --repo "$FULL" >/dev/null 2>&1; then
    if "$GH" release view "$TAG" --repo "$FULL" --json assets --jq '.assets[].name' | grep -q "Windows"; then
        echo "Сборка для Windows в релизе $TAG есть."
    else
        echo ""
        echo "Сборки для Windows в релизе $TAG пока нет."
        RUN_ID="$("$GH" run list --repo "$FULL" --workflow build.yml --limit 20 --json databaseId,headBranch,status \
                   --jq "[.[] | select(.headBranch == \"$TAG\")][0].databaseId" 2>/dev/null)"
        RUN_STATUS=""
        [ -n "$RUN_ID" ] && RUN_STATUS="$("$GH" run view "$RUN_ID" --repo "$FULL" --json status,conclusion --jq '.status + " " + .conclusion')"
        # no run for this release yet, or a finished one that left no Windows zip: build again
        if [ -z "$RUN_ID" ] || echo "$RUN_STATUS" | grep -q "^completed"; then
            echo "Запускаю сборку на GitHub..."
            "$GH" workflow run build.yml --repo "$FULL" --ref "$TAG" || fail "Не удалось запустить сборку. Проверь, что в репозитории есть .github/workflows/build.yml."
            RUN_ID=""
            for i in 1 2 3 4 5 6 7 8 9 10 11 12; do
                sleep 5
                RUN_ID="$("$GH" run list --repo "$FULL" --workflow build.yml --limit 5 --json databaseId,headBranch \
                           --jq "[.[] | select(.headBranch == \"$TAG\")][0].databaseId" 2>/dev/null)"
                NEW_STATUS="$("$GH" run view "$RUN_ID" --repo "$FULL" --json status --jq .status 2>/dev/null)"
                [ -n "$RUN_ID" ] && [ "$NEW_STATUS" != "completed" ] && break
            done
        fi
        if [ -n "$RUN_ID" ]; then
            echo "Сборка идёт (обычно 10-15 минут). Окно можно не закрывать, оно покажет результат."
            if "$GH" run watch "$RUN_ID" --repo "$FULL" --exit-status --interval 20; then
                echo ""
                echo "Сборка для Windows готова и добавлена в релиз $TAG."
            else
                echo ""
                echo "Сборка для Windows не удалась. Последние строки ошибки:"
                echo "----------------------------------------"
                "$GH" run view "$RUN_ID" --repo "$FULL" --log-failed 2>/dev/null | tail -40
                echo "----------------------------------------"
                echo "Пришли этот текст Claude."
            fi
        fi
    fi
fi

echo ""
echo "Готово: https://github.com/$FULL"
open "https://github.com/$FULL"
read -r -p "Нажми Enter, чтобы закрыть окно... "
