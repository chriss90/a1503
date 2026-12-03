# Do sprawdzenia w oryginale

Lista pytań, na które nie odpowiadają pliki ani pomoc lokalnej instalacji. Część A wymaga działającej
gry, część B samego a1503. Wynik wpisz pod punktem, odhacz go i przenieś ustalenie do
[dokumentacji rozwoju](DEVELOPMENT.md). Nie dodawaj tu zrzutów ekranu ani danych gry.

Przy pomiarach czasu zapisz tempo gry i powtórz pomiar co najmniej dwa razy. Najwięcej zmieni blok
„Statki i stocznie”, bo na jego założeniach opierają się wersje reguł 25–27.

## A. Działająca gra

### Statki i stocznie

Prędkość (wersja 26):

- [ ] Czas rejsu pustego statku każdego typu na tej samej, prostej trasie. Porównać stosunki z `HEAD`.
- [ ] Ten sam rejs z połową ładunku i z pełnymi ładowniami. U nas pełny statek traci jedną trzecią
      prędkości, a spadek jest liniowy (`kFullCargoSlowdown`).
- [ ] Skala: ile pól na sekundę płynie pusty mały statek handlowy. U nas 2; z wozu targowego 220
      wychodziłoby o 12,5% więcej.

Szlaki (wersja 25):

- [ ] Kolejność na przystanku: czy statek najpierw wyładowuje, a potem ładuje (tak jest u nas).
- [ ] Największa liczba przystanków. U nas 16.
- [ ] Czy ten sam towar może wystąpić na jednym przystanku dwa razy. U nas nie.
- [ ] Co się dzieje, gdy akcji nie da się wykonać: czy pomijana jest akcja, czy cały przystanek,
      i po ilu próbach pojawia się ostrzeżenie. U nas pomijana jest akcja, ostrzeżenie za trzecim razem.

Stocznie (wersja 27):

- [ ] Czas budowy każdego typu statku.
- [ ] Anulowanie zlecenia: czy wraca złoto i materiały, w całości czy w części.
- [ ] Które statki buduje mała, a które duża stocznia. Pomoc mówi tylko o „małych” i „większych”,
      więc sprawdzić przede wszystkim średni statek handlowy.
- [ ] Czy duża stocznia wymaga badań. Dane obiektu podają tylko poziom mieszkańców, a opracowanie
      internetowe wymienia badanie dużego statku.
- [ ] Czy kontor musi leżeć w zasięgu stoczni i skąd dokładnie schodzą materiały.
- [ ] Czy można zlecić kilka statków naraz i czy zlecenia tworzą kolejkę.
- [ ] Co się dzieje ze zleceniem, gdy zburzymy stocznię. U nas przepada bez zwrotu.
- [ ] Największa liczba statków gracza (istnieje komunikat o osiągnięciu limitu).
- [ ] Utrzymanie statku: kwota na ekranie finansów, pozycja i okres naliczania dla każdego typu.
      Sprawdzić też, czy dotyczy statków otrzymanych na starcie scenariusza (u nas tak).
- [ ] Gdzie pojawia się gotowy statek i skąd bierze się jego nazwa.
- [ ] Koszt i czas badań średniego i dużego statku handlowego oraz dział okrętowych; czy wymagają
      uniwersytetu. U nas pierwsze dwa kosztują 25 i 50 punktów wiedzy i trwają 60 s.

Pozostałe działania na statku:

- [ ] Ładunek wyrzucony za burtę: czy wylatuje wszystko naraz, jak długo pływa i kto może go podnieść.
      Czy da się to zrobić podczas szlaku handlowego (u nas nie).
- [ ] Zmiana nazwy: największa długość i dozwolone znaki.
- [ ] Naprawa: zasięg stoczni, koszt i czas. Zatopienie i sprzedaż: kto kupuje i za ile.

### Miasta, handel i ludzie

- [ ] Funkcja punktu `SLICE` (porównać zapis przed zmianą budynku i po niej).
- [ ] Parametry `VK`/`EK`: zapisać grę z jednym ustawieniem sprzedaży, potem zmienić tylko ilość.
- [ ] Bajt koloru gracza: ten sam scenariusz zapisany z dwoma kolorami.
- [ ] Kiedy gra stosuje poszczególne wartości `PreisLevel` (porównać ceny sprzedaży).
- [ ] Liczba mieszkańców obcych miast na pasku stanu. U nas jest to pojemność domów.
- [ ] Zasięg rozpoznawania wyspy przez statek. U nas 12 pól.

### Badania i sąd

- [ ] Czy pula wiedzy jest wspólna dla miast i ile badań może trwać jednocześnie.
- [ ] Sąd i bandyci: kiedy się pojawiają, co kradną i jak sąd zmienia częstotliwość.

### Produkcja i górnictwo

- [ ] Pełny cykl wzrostu i zbioru każdej uprawy oraz los sadzonek zapisanych w scenariuszu.
- [ ] Znaczenie flag złóż, ich typy i przypisanie oraz sposób odkrywania.

### Grafika i świat

- [ ] Do czego odnoszą się identyfikatory `WHALE` i kiedy pojawiają się zwierzęta.
- [ ] Wartości `ANIM` 256 i 512 oraz użycie głębi pikseli (`Z`), także przy wodzie.
- [ ] Skala wysokości, tekstura, połysk i krycie morza, bajty krycia, orientacja świata.
- [ ] Prędkość nurtu i wygląd wodospadów.

## B. Okno a1503

Interfejs sprawdzają automatyczne testy z programowym rendererem SDL na macOS. Panel stoczni
sprawdzono także w rzeczywistych oknach SDL z Cocoa/Metal w 1280×800 i 640×480: po 63 sprawdzenia,
bez ręcznego sterowania oknem. Badania mają po 64 sprawdzenia w każdej z czterech kombinacji
rozdzielczości i renderera, w tym zlecenie obu badań statków. Rendery przejrzano.
Do ręcznego obejrzenia i przeklikania pozostają:

- [ ] Edytor szlaku z wieloma przystankami, także w oknie 640×480.
- [ ] Linię „ETA | speed” w panelu ładunku płynącego statku.
- [ ] Panel stoczni: wybór typu, braki, postęp, anulowanie i pojawienie się statku na mapie.
- [ ] Kliknięcie stoczni w zwykłym scenariuszu, np. w `S01_07_01`, gdzie miasto ma towary na mały statek.
- [x] Czytelność renderu panelu stoczni w 640×480: osobny pełny widok, większy tekst oraz tabela
      kosztów i zapasów. Obejrzano rendery programowe i natywnego okna Metal; kwoty nie są ucinane
      przy sprawdzonych kosztach i budżecie. Ręczna obsługa całego okna pozostaje w punkcie powyżej.
- [x] Czytelność i nawigacja renderu badań w 640×480: filtry, wymagania wstępne, koszty,
      aktywny projekt i przejście do jego miasta. Sprawdzono programowe oraz natywne okno Metal.
- [ ] Dwa nowe badania statków w panelu szkoły — ręczna próba; automatyczny test SDL potwierdza
      zlecenie obu, ich koszty i wymagane wcześniejsze badanie.
- [ ] Wybór portu szlaku kliknięciem własnego kontoru na mapie i wiersz „Stock | room | load”.
- [ ] Wyrzucenie ładunku za burtę i zmianę nazwy statku. Polskie litery spoza CP1252 wyświetlają się
      jako „?”, choć zapis zachowuje pełną nazwę.
- [ ] Wczytanie zapisu po zbudowaniu statku: ta sama nazwa, miejsce, ładunek i szlak.
- [ ] Wczytanie starszego zapisu (wersja 26 lub niższa): bez stoczni i bez utrzymania statków.
- [ ] Natywne wklejanie i wprowadzanie tekstu na Windows/CrossOver.
