# a1503

Otwarty silnik do klasycznej gry strategiczno-ekonomicznej z 2002 roku. Pozwala przeglądać wyspy i scenariusze, budować osady, zarządzać produkcją i wyznaczać szlaki handlowe. Do uruchomienia potrzebujesz plików z własnej instalacji gry.

## Uruchomienie

Jeśli masz dostępne polecenie `brew`, zainstaluj zależności i uruchom launcher z katalogu projektu.

```sh
brew install cmake ninja sdl3
./a1503.command --data "/ścieżka/do/instalacji"
```

Wskaż katalog zawierający `ToolGfx/Startup.tex`. Przy kolejnych uruchomieniach wystarczy `./a1503.command`. Pełną listę opcji wyświetla `./a1503.command --help`.

## Podstawowe sterowanie

- `WASD` lub strzałki przesuwają mapę, a kółko zmienia powiększenie.
- `C` otwiera budowę, `X` przełącza burzenie. Drogi, pola i las można wyznaczać przeciągnięciem.
- Spacja przełącza pauzę, a `1`–`4` zmieniają tempo gry.
- `F5` zapisuje grę, a `F9` ją wczytuje. Zapisy pod własnymi nazwami są w **Options → Saved games**.

## Rozwój projektu

[Historia zmian, plan i dokumentacja techniczna](docs/DEVELOPMENT.md)

## Licencja

[GPL-3.0-or-later](LICENSE)

*Anno* jest znakiem towarowym Ubisoft. Projekt nie jest powiązany z Ubisoft, Max Design ani Sunflowers.
