# Dokumentacja rozwoju a1503

Tu prowadzimy historię zmian, listę kolejnych prac i notatki techniczne. Instrukcja na start jest w [README](../README.md), a zasady aktualizacji w [SOP](SOP.md).

## Changelog

- [x] Badania mają pełny widok na tle panelu odczytywanym z instalacji, bez dużego obrazka budynku.
  Większy tekst rozdziela koszty, brakującą wiedzę i złoto, stan projektu oraz jego wymagania.
  Trzy karty mieszczą się także w 640×480. Dawne przyciski obrazka nie nakładają się na nowy panel.
- [x] All pokazuje tematy dostępne według wersji zapisu, Ready możliwe do rozpoczęcia w wybranej
  instytucji, Locked niewykonane i nieaktywne tematy z blokadą, Done ukończone.
  Puste filtry mają własny opis i bezpieczne stronicowanie. Wybór jest rozpoznawany po temacie,
  także po zmianie liczby wyników; nie zależy od dawnego numeru wiersza.
- [x] Góra/dół wybiera temat, Home/End skrajny, lewo/prawo oraz Page Up/Page Down zmieniają stronę.
  Kółko przewija badania bez przybliżania mapy pod panelem. Enter zleca wybrany widoczny temat;
  powtórzenie nie składa kolejnego zlecenia. Zmiana filtra, strony, zaznaczenia, instytucji
  lub widoku unieważnia stary podgląd akcji, a opłata jest ponownie sprawdzana w aktualnym modelu.
- [x] Show prerequisite przechodzi do wymaganego tematu, bez kupowania go. Ukrywający go filtr
  jest usuwany. Ten sam mechanizm obsługuje przejście Research ze stoczni, także przy Done.
  Show university wybiera rzeczywisty własny uniwersytet wskazany przez zasięg szkoły.
- [x] Show active research i link przy projekcie innego miasta pokazują właściwe miasto oraz
  istniejącą instytucję prowadzącą dany temat. Wybór preferuje instytucję z dostępem do tego badania.
  Gdy instytucji nie ma, przejście prowadzi do własnego miasta, gdzie można ją odbudować.
  Utrata własności lub błędne miasto blokują przejście. Nawigacja nie wydaje złota ani wiedzy.
- [x] Karta aktywnego projektu pokazuje procent, sekundy gry, faktyczną przyczynę pauzy i nazwę
  drugiego miasta. Nie myli braku dostępu oglądanej szkoły ze stanem pracy w mieście projektu.
  Brak danych mieszkańców jest nazwany wprost, zamiast przedstawiać nieznaną wiedzę jako zero.
- [x] Back to city i Escape wracają do miasta, Locate school centruje instytucję. Przytrzymany
  Escape nie przenosi potem do menu. Kliknięcia i kółko na mapie pozostają obsługiwane przez mapę;
  karty główne, okna zapisu i audio zachowują własne sterowanie.
- [x] Filtry są wyliczane raz dla renderowanego zestawu kart, bez ponownego pomiaru dla licznika stron.
  All i Done nie wyliczają gotowości każdego tematu; korzystają z wersji reguł i stanu projektów.
- [x] Weryfikacja badań: build release bez błędów i 26 008 sprawdzeń CTest bez błędów.
  Panel przeszedł po 64 sprawdzenia w 1280×800 i 640×480 na rendererze programowym i Cocoa/Metal
  (256), a stocznie po 63 regresje w dwóch rozdzielczościach (126): łącznie 382 sprawdzenia UI.
  Obejrzano rendery tematów statków, aktywnego i wstrzymanego projektu, braków oraz innego miasta.
  Medium trader pobrał 25 punktów wiedzy i 400 złota, a Large trader 50 punktów i 800 złota
  po wymaganym badaniu. Przypadki obejmują zmianę wyników między renderem a kliknięciem,
  utratę instytucji i miasta, brak danych oraz dawne reguły z jednym tematem.
  Testy są automatyczne; nie zastępują ręcznego porównania z oryginałem ani próby Windows/CrossOver.
  Skrypty, preferencje i zrzuty pozostają w `/tmp`. Do repozytorium nie dodano oryginalnych assetów.

- [x] Po aktualizacji repozytorium do `775250c` uwzględniono szlaki wieloportowe, prędkości statków
  i stocznie. Kontynuacja poprawia panel stoczni wskazany na liście sprawdzeń jako zbyt drobny.
- [x] Stocznia ma własny widok na tle odczytywanym z instalacji. Wybór Small / Medium / Large
  jest oddzielony od Build ship. Większy tekst pokazuje ładownie, pojemność, czas i utrzymanie;
  tabela Need / Stock zawiera koszt złota i materiałów oraz bieżące zapasy miasta. Braki są wyróżnione.
  Podczas budowy kolumna Paid pokazuje kwoty podlegające pełnemu zwrotowi według modelu wersji 27.
- [x] Postęp budowy ma pasek, procent i pozostałe sekundy gry. Gotowy statek oczekujący na wodowanie
  ma osobny stan. Anulowanie leży w innym miejscu niż zlecenie, więc podwójne kliknięcie Build
  nie anuluje świeżej budowy. Powtórne Cancel nie zamawia statku ani nie zwraca kosztów drugi raz.
- [x] Sterowanie stocznią sprawdza aktualny budynek, właściciela, typ i stan zlecenia oraz zgodność
  z widokiem pokazanym w ostatnim renderze. Zmiana typu, zlecenie, anulowanie, uruchomienie innego
  panelu i zmiana scenariusza unieważniają stare cele akcji. Przed zapłatą nadal działa bieżąca
  kontrola kosztów i badań modelu. Dawne obszary przycisków obrazka budynku nie nakładają się na panel.
- [x] Kliknięcie materiału otwiera ten towar w magazynie miasta stoczni. Research prowadzi do
  własnej szkoły lub uniwersytetu tego miasta na stronę wymaganego badania; nie kupuje badania.
  Gdy instytucji brakuje, panel wyjaśnia konieczność jej budowy. Back to city i Locate yard
  nawigują bez składania zlecenia. Wybór typu jest pamiętany przy powrocie do tej samej stoczni.
- [x] Lewo/prawo i Page Up/Page Down zmieniają typ, Home/End wybierają skrajny, Enter zleca
  pokazany statek. Zlecenia trwające są chronione przed Enter i zmianą typu. Kółko nad wyborem typu
  go przełącza, a nad resztą panelu nie przybliża mapy. Escape wraca do miasta także przy kursorze
  nad mapą; przytrzymanie nie wyrzuca potem do menu. Okna zapisu i audio zachowują własną klawiaturę.
- [x] Weryfikacja nowego panelu: build release bez błędów, 26 008 sprawdzeń CTest bez błędów
  oraz 252 sprawdzenia interfejsu — po 63 w 1280×800 i 640×480 na rendererze programowym
  oraz Cocoa/Metal. Test Metal otwierał rzeczywiste okno SDL i prezentował klatki; przejrzano jego
  rendery kosztów i budowy. To test automatyczny, bez ręcznego sterowania oknem.
  Obejmuje kliknięcie stoczni w `S01_07_01`, zlecenie i wodowanie oraz zapis i wczytanie
  z tym samym statkiem, pozycją i złotem. Skrypt testowy, preferencje, zapisy i zrzuty pozostają
  w `/tmp`. Do repozytorium trafiają kod i dokumentacja; oryginalne assety pozostają w instalacji.

- [x] Pytania do sprawdzenia w działającej grze i w oknie a1503 są zebrane w jednym miejscu:
  [lista do sprawdzenia](DO_SPRAWDZENIA.md).
- [x] Nowe gry używają wersji reguł 27, Shipyards. Własna stocznia buduje statki handlowe. Cena, towary,
  ładownie, utrzymanie, prędkość i wymagane badanie są czytane w czasie działania z `Figuren.dat`
  (`LOGIC`, `BAUWARE`, `FORSCHTYPE`, `WARE`). Mała stocznia buduje małe statki, duża wszystkie;
  podział i potrzebne towary opisują `help/Kleine_Werft.htm`, `help/Werft.htm`, `help/schiffe.htm`
  i `help/Schiff_bauen.htm`.
- [x] Nasze reguły stoczni: jedno zlecenie naraz, zapłata z góry z magazynu miasta, pełny zwrot przy
  anulowaniu, czas 0,08 s gry na sztukę złota (`kShipBuildSecondsPerGold`), utrata zlecenia razem
  ze stocznią. Statek pojawia się na wolnym polu wody połączonym z otwartym morzem, w miarę możliwości
  4 pola od stoczni (najwyżej 12), poza budynkami stojącymi w wodzie. Gdy takiego pola nie ma, gotowy statek czeka.
- [x] Dwa nowe badania: Medium trader (25 punktów wiedzy, 400 złota) i Large trader (50 punktów,
  800 złota, po średnim). Koszty pochodzą z [poradnika](https://anno-capsu.netlify.app/1503/research_trees), czas 60 s jest nasz.
- [x] Wszystkie statki gracza, także otrzymane na starcie, kosztują utrzymanie na minutę (bajt 21 `LOGIC`; okres jest przypuszczeniem).
  Zapisy do wersji 26 go nie naliczają.
- [x] Panel statku: **Overboard** wyrzuca cały ładunek po drugim kliknięciu, a kliknięcie nazwy pozwala
  ją zmienić. Wyrzucone towary znikają. Czcionki gry nie mają polskich liter spoza CP1252, więc
  w ich miejscu widać „?”, ale nazwa w zapisie pozostaje pełna.
- [x] Edytor szlaku wersji 25 podaje bieżący zapas portu, a przy załadunku także miejsce w statku
  i ilość do załadowania. Kliknięcie własnego kontoru na mapie wybiera port bieżącego przystanku.
- [x] Druga liczba `HEAD` w `Figuren.dat` to prędkość: wartości statków w `Figuren.classic` pomnożone
  przez 1000 są równe prędkościom z [poradnika](https://anno-capsu.netlify.app/1503/ships). Jednostka w grze pozostaje nieznana.
- [x] Weryfikacja wersji 27: build release bez błędów, 26 008 sprawdzeń bez błędów. Wszystkie 23 stocznie
  ze scenariuszy przyjęły zlecenie i zwodowały statek najwyżej 5 pól od siebie. Testy SDL w 1280×800
  i 640×480: po 51 sprawdzeń edytora szlaku i po 42 stoczni i statku, w tym
  zlecenie w prawdziwym scenariuszu, zapis i wczytanie z tym samym statkiem i złotem. W 640×480 opisy w panelu stoczni
  są bardzo drobne, jak w panelu badań. Nie uruchomiono zwykłego okna ani oryginalnej gry.

- [x] Nowe gry używają wersji reguł 26, ShipSpeeds. Ładunek zwalnia statek: pełne ładownie odejmują
  jedną trzecią prędkości, a częściowe proporcjonalnie mniej. Samą zależność opisują
  `help/Handelsschiffe.htm`, `help/Kriegsschiffe.htm` i `help/Waren_ueberBord.htm`. Wielkość
  i liniowy przebieg są naszym założeniem (`kFullCargoSlowdown`), bo lokalna instalacja ich nie podaje.
- [x] Prędkość pustego statku zależy od jego typu. Proporcje między typami są czytane w czasie
  działania z chunku `HEAD` w `Figuren.dat` (potwierdzone później, zob. wersja 27): jeździec ma tam więcej niż piechota,
  a piechota więcej niż katapulta, a wartości statków 1501–1508 są o ok. 20% wyższe niż
  w `Figuren.classic`. Jednostka jest nieznana. Przyjęliśmy skalę, w której pusty mały statek
  handlowy zachowuje dotychczasowe 2 pola/s. Bez danych postaci obowiązuje 2 pola/s.
  Stosunek jest liczony przy wczytaniu, więc działa też z wartościami z innego wydania.
- [x] Z `LOGIC` odczytujemy liczbę ładowni, zgodną dla wszystkich statków we wszystkich scenariuszach.
  Bajt 17 ma u nich zawsze 50, więc tony na ładownię to przypuszczenie.
- [x] Ruch i wszystkie ETA liczą prędkość jedną funkcją `ship_speed`. Panel ładunku płynącego statku
  podaje procent prędkości pustego statku. ETA dotyczy bieżącego odcinka z ładunkiem na pokładzie.
  Zapisy do wersji 25 zachowują stałe 2 pola/s bez względu na typ i ładunek.
- [x] Weryfikacja prędkości: build release bez błędów, 25 748 sprawdzeń bez błędów oraz po 49 sprawdzeń
  SDL w 1280×800 i 640×480. Obejrzano panel ładunku w obu rozdzielczościach. Nie porównano prędkości z działającą
  instalacją oryginalnej gry.

- [x] Nowe gry używają wersji reguł 25, TradePlans. Szlak może mieć od 2 do 16 przystanków,
  a każdy przystanek cztery akcje: dwie załadunku i dwie wyładunku, po najwyżej cztery towary.
  Liczbę akcji i towarów podaje `help/AH_festlegen.htm`; limit 16 przystanków jest nasz.
- [x] Sąsiednie przystanki, także ostatni i pierwszy, leżą w różnych miastach. Towar występuje
  na przystanku raz, a ilość dotyczy jednej wizyty. Statek najpierw wyładowuje, potem ładuje,
  żeby zwolnić ładownie. Tę kolejność przyjęliśmy sami; pomoc jej nie podaje.
- [x] Akcja, która niczego nie przeniosła, jest pomijana w danym obiegu. Dotyczy to też wszystkich
  akcji przystanku bez kontoru w zasięgu: statek płynie dalej. Każda akcja ma własny licznik,
  a trzecie pominięcie z rzędu zgłasza zdarzenie. Alert ! otwiera pierwszy
  przystanek z akcją pominiętą co najmniej trzy razy.
- [x] Plan nie rezerwuje ładunku: wyładunek bierze wskazany towar ze wszystkich ładowni, także
  załadowany ręcznie. Pauza, wznowienie, usunięcie i ręczny rozkaz rejsu działają jak w wersji 24.
- [x] Edytor wersji 25 wybiera przystanek, port, akcję, pozycję towaru, towar i ilość. Ma przyciski
  Add stop, Remove stop i Port stock. Działający plan można przeglądać bez edycji.
  Mapa pokazuje cały obieg wybranego statku białą linią i znaczniki postojów.
  W porównaniu z edytorem dwóch portów brakuje Swap ports oraz wartości Stock, Room i Loadable;
  zapas pokazuje Port stock dla jednego przystanku.
- [x] Dziennik zapisuje plan w wierszu `ship_plan`, od wersji 25. Wiersze `ship_trade` zachowują
  format i dotychczasowe działanie, a gry z reguł do wersji 24 poprzedni edytor dwóch portów.
- [x] Weryfikacja szlaków wieloportowych: build release bez błędów i 25 720 sprawdzeń bez błędów,
  w tym 58 nowych (poprzedni stan to 25 662). Interfejs: po 46 sprawdzeń SDL w 1280×800 i 640×480, na portach tworzonych
  w pamięci. Obejrzano rendery projektu i ostrzeżenia w 640×480 oraz działającego szlaku,
  ostrzeżenia i edytora wersji 24 w 1280×800. Program i zrzuty pozostają poza repozytorium.

- [x] Nowe gry używają wersji reguł 24, TradeContinuity. Nieudany załadunek na szlaku jest pomijany
  w danym obiegu: statek odwiedza drugi port i wraca, zamiast czekać bez końca przy pustym źródle.
  Dotyczy też braku pasujących lub pustych ładowni. Instrukcja lokalna opisuje pomijanie akcji
  w `help/AH_festlegen.htm`. Wersje do 23 zachowują poprzednie oczekiwanie na towar.
- [x] Pominięcie załadunku zachowuje inne towary na pokładzie. Pusty kurs nie dodaje dostawy
  do magazynu docelowego. Po uzupełnieniu źródła lub zwolnieniu miejsca automat znów ładuje towar
  przy kolejnym odwiedzeniu portu.
- [x] Szlak liczy kolejne nieudane załadunki i zeruje licznik po załadowaniu dodatniej ilości,
  również części zamówienia. Trzecia porażka tworzy zdarzenie diagnostyczne, a kolejne nie powtarzają
  tego zdarzenia co sekundę. Postój po utracie kontoru nie nalicza kolejnych prób załadunku.
- [x] Od trzeciej porażki HUD pokazuje klikalny alert ! z opisem szlaku. Kliknięcie wybiera statek
  i otwiera jego edytor; kolejne przechodzą po dotkniętych jednostkach. Alert obejmuje własne statki
  i znika po udanym załadunku lub usunięciu szlaku. Nie przerywa rejsu i nie wydaje polecenia statkowi.
  Okno zapisu blokuje tę nawigację. Alert jest tekstowy; powiązanie nagrania mowy z komunikatem
  błędu szlaku pozostaje nieustalone.
- [x] Attention obejmuje także płynący szlak z trzema pominięciami. Faza Sailing without shipment
  odróżnia pusty kurs do odbiorcy od powrotu po ładunek. Panel pokazuje ostatni załadunek, ostatni
  wyładunek i liczbę pominiętych załadunków.
- [x] Pause route w wersji 24 zachowuje porty, towar, limit ilości oraz zarezerwowaną dostawę.
  W ruchu statek zatrzymuje się przy następnym punkcie nawigacyjnej łamanej, a na kotwicy od razu.
  Nie opróżnia przy tym ładowni ani nie rozpoczyna następnego odcinka. Lokalna pomoc opisuje
  zatrzymanie przy następnym punkcie w `help/AH_stoppen.htm`.
- [x] Resume route odtwarza zachowany dalszy kurs. Można także anulować żądanie pauzy, zanim
  statek dojdzie do punktu. Powtórne polecenie tego samego stanu jest odrzucane, bez nowej akcji.
  Po wznowieniu zarezerwowany towar jest dostarczany raz. Ręczne przeładunki pozostają zablokowane,
  gdy na pokładzie jest dostawa przypisana do automatu, również podczas pauzy.
- [x] Delete route jest osobnym przyciskiem wersji 24. Usuwa automat oraz zachowany kurs,
  pozostawiając towary fizycznie na pokładzie i ustawienia w projekcie edytora. Ręczny rozkaz rejsu
  nadal usuwa automat. W starszych zapisach Stop route nadal działa jak dotychczasowe anulowanie.
- [x] Filtr Paused pokazuje wstrzymane szlaki i żądania zatrzymania przy następnym punkcie.
  Enter nie wznawia ani nie zatrzymuje istniejącego szlaku. Nawigacja do zapasów i powrót z edytora
  także nie zmieniają pauzy. Nowe przyciski pozostają jawnie rozdzielone od edycji projektu.
- [x] Wstrzymany szlak pozostaje widoczny na mapie, ze złotym kolorem zapamiętanego kursu.
  Resume ETA opisuje pozostały czas zachowanego odcinka, bez doliczania czasu pauzy.
  Flota przy oczekiwaniu na zatrzymanie pokazuje czas do najbliższego punktu, a nie do końca odcinka.
  Panel odczytuje bieżącą fazę zamiast utrzymywać nieaktualny komunikat żądania pauzy.
- [x] Dziennik wersji 24 obsługuje pause_ship_trade i resume_ship_trade. Odtworzenie zachowuje
  miejsce postoju, resztę kursu, zarezerwowaną dostawę i historię pominięć. Starsze wersje odrzucają
  te nowe polecenia; istniejące ship_trade i stop_ship_trade zachowują format i znaczenie.
- [x] Weryfikacja ciągłości szlaków: build release bez błędów, 25 657 sprawdzeń CTest bez błędów
  oraz 166 sprawdzeń SDL w 1280×800 i 640×480. Obejrzano render pauzy, wstrzymanej floty i alertu.
  Regresje obejmują starsze oczekiwanie, pomijanie pustego załadunku, trzecią porażkę,
  utratę i odbudowę kontoru, ładunek innego rodzaju, anulowanie pauzy, postój i wznowienie,
  ręczny rozkaz oraz odtworzenie częściowego dziennika z ładunkiem na pokładzie.
  Testy interfejsu używają portów tworzonych w pamięci, a skrypty i zrzuty pozostają w `/tmp`.
  Oryginalne assety nie zostały dodane do repozytorium.

- [x] Flota ma dodatkowy filtr Attention. Obejmuje szlaki z brakującym dostępem do portów,
  pustym magazynem załadunku, brakiem miejsca dla wskazanego towaru lub nieprawidłowym zamówieniem.
  Jednostki wymagające uwagi mają wyróżnioną nazwę również na pełnej liście.
- [x] Order we flocie przełącza nazwę, malejący ładunek, czas dopłynięcia i stan.
  Przy sortowaniu ETA najpierw są płynące jednostki, potem statki na kotwicy;
  remisy rozstrzyga nazwa i identyfikator. Nazwy porównywane są bez rozróżniania wielkości liter.
- [x] Zmiana zapasu lub ETA zachowuje zaznaczony statek według identyfikatora,
  także po przemieszczeniu wiersza w sortowaniu. Dotyczy to również wyboru miasta w sortowanej liście.
  Kliknięcie korzysta z tożsamości wiersza widocznego w ostatnim renderze, a nie z nowego porządku.
- [x] Zmiana karty, filtra, porządku lub przewinięcie unieważniają stare cele kliknięć.
  Render innego panelu także je usuwa. Przed otwarciem statku ponownie sprawdzana jest własność,
  rodzaj jednostki i dostępność ładowni. Pusta lista nie pozostawia aktywnego starego wyboru.
- [x] Enter na liście floty otwiera ładunek, a spacja lub prawy przycisk na wierszu otwierają szlak.
  Otwarcie edytora ani nawigacja po flocie nie wydają polecenia statkowi i nie tworzą wpisu dziennika.
- [x] Szlak pokazuje bieżącą fazę: dopłynięcie po ładunek, dostawę, gotowość do wyładunku,
  powrót, gotowość do załadunku, czekanie na towar, brak miejsca lub niedostępność portów.
  Opisy rozróżniają port źródłowy, docelowy i utratę obu. Kontrola odczytuje aktualne kontory
  względem zapisanych miejsc postoju, również zanim automat odświeży swój znacznik blokady.
- [x] Utrata źródła podczas dostawy jest ostrzeżeniem, a nie fałszywym komunikatem zatrzymania rejsu.
  Dostępny port docelowy nadal może odebrać już załadowany towar według istniejących reguł symulacji.
  Diagnostyka nie przestawia fazy ani trasy automatu.
- [x] ETA jest liczone z całej pozostałej łamanej kursu i prędkości istniejącego modelu statków,
  z zaokrągleniem w górę do sekundy gry. Aktualizuje się po ruchu; pauza nie zmienia czasu gry.
  Widzą je lista floty, aktywny szlak i panel ładunku podczas własnego rejsu.
- [x] Panel szlaku pokazuje zapas wskazanego towaru w obu miastach, miejsce w pasujących ładowniach
  oraz ilość możliwą do załadowania według bieżącego zapasu, limitu rejsu i wolnych ładowni.
  Częściowo pusta ładownia innego towaru nie jest traktowana jak wolna ładownia.
  Loadable jest pomiarem aktualnego stanu, bez prognozy produkcji i stanu po przyszłym wyładunku.
- [x] Source stock i Destination stock otwierają właściwe miasto i towar na karcie Stock.
  Nie zatrzymują działającego szlaku, nie zmieniają handlu ani nie przenoszą ładunku.
  Brak uprawnień lub nieprawidłowy towar wyłączają przejście.
- [x] Swap ports zamienia miasta w niezapisanym projekcie szlaku; zachowuje towar i limit ilości.
  Działający automat wymaga jawnego zatrzymania przed edycją. Samo przestawienie projektu nie kosztuje
  i nie tworzy akcji rozgrywki.
- [x] Przy kursorze nad wierszem edytora lewo/prawo zmieniają port, towar lub ilość.
  Ilość zachowuje kroki Ctrl 1 t, zwykły 10 t i Shift 50 t oraz limit pojemności.
  Enter uruchamia poprawny projekt jednokrotnie. Powtarzany Enter nie wydaje kolejnych rozkazów,
  a Enter na aktywnym szlaku nie działa jak Stop route.
- [x] Escape zamyka edytor również przy kursorze nad mapą. Przytrzymany klawisz jest przechwytywany
  do zwolnienia, więc nie przenosi zaraz potem do menu. Utrata fokusu okna porządkuje ten stan.
  Okna zapisu i opcje zachowują własną obsługę klawiatury.
- [x] Powiększono wartości i opisy w edytorze szlaków. Długie nazwy portów są skracane funkcją
  zachowującą pełne znaki UTF-8. Obejrzano render floty, projektu, dostawy i ostrzeżenia o utracie źródła
  w 1280×800 oraz 640×480.
- [x] Weryfikacja floty: build release bez błędów, 25 580 sprawdzeń CTest bez błędów,
  98 sprawdzeń interfejsu w dwóch rozdzielczościach oraz 19 regresji paneli gracza.
  Kontrolowane porty i statki powstają wyłącznie w pamięci testu. Skrypty i zrzuty pozostają w `/tmp`;
  oryginalne grafiki nadal są odczytywane z lokalnej instalacji, bez dodawania assetów do repozytorium.
  Reguły ruchu, format dziennika i gospodarka szlaków pozostają dotychczasowe.

- [x] Badania rozróżniają dostęp wybranej szkoły od obecności uniwersytetu w mieście.
  Szkoła w zasięgu własnego uniwersytetu tego samego miasta może rozpocząć tematy zaawansowane;
  poza nim pozostają tematy podstawowe. Regułę opisuje lokalna pomoc `help/Forschung.htm`.
- [x] Wybrana instytucja musi istnieć w aktualnej mapie, a cały jej obrys musi należeć do gracza.
  Zasięg uwzględnia rozmiar i obrót obu budynków oraz promień uniwersytetu z danych instalacji.
  Uniwersytet obcego gracza lub drugiego miasta nie udostępnia badań wybranej szkole.
- [x] Panel pokazuje, czy szkoła ma dostęp do uniwersytetu. Przycisk University przenosi do
  wspierającego uniwersytetu, a przy braku zasięgu do najbliższego własnego w tym mieście.
  Najpierw wybierany jest budynek rzeczywiście udostępniający badania; remisy mają stałą kolejność.
  Usunięty budynek jest sprawdzany ponownie przed przejściem. Nawigacja nie zapisuje akcji ani kosztu.
- [x] Blokady tematu rozróżniają badanie wstępne, brak uniwersytetu, uniwersytet poza zasięgiem,
  trwający projekt, limit wiedzy, brakującą wiedzę i brakujące złoto. Odrzucony start nie pobiera opłaty
  ani nie tworzy wpisu w dzienniku. Ponowne kliknięcie aktywnego projektu nie pobiera drugiej opłaty.
- [x] Wiersze badań pokazują pasek postępu. Projekt aktywny, ukończony i wstrzymany mają odrębny stan;
  wstrzymanie podaje powód: brak instytucji, uniwersytetu, domów, miasta lub danych mieszkańców.
  Stan trwającej pracy pochodzi z miasta projektu. Oglądanie jej w szkole poza zasięgiem
  nie oznacza fałszywie wstrzymania pracy prowadzonej przez uniwersytet.
- [x] Panel zachowuje nazwę miasta prowadzącego projekt przy oglądaniu go w innym mieście.
  Home/End oraz Page Up/Page Down przewijają strony badań przy kursorze nad panelem.
  Pierwsza i ostatnia strona ograniczają przewijanie; okna opcji zachowują własną obsługę klawiszy.
- [x] Weryfikacja badań: pełny build release, 25 520 sprawdzeń CTest bez błędów oraz 50 sprawdzeń
  interfejsu SDL w 1280×800 i 640×480. Obejrzano render dostępu do badań, pracy i pauzy.
  Regresje obejmują granice własności, obrót, zasięg, uniwersytety innych miast,
  stabilny wybór celu, ceny, blokady oraz zgodność stanu postępu z krokiem symulacji.
  Testy interfejsu i zrzuty pozostają w `/tmp`; tekstury są odczytywane z lokalnej instalacji.
- [x] Ta zmiana dodaje kontrolę instytucji przy starcie z interfejsu i diagnostykę istniejącego modelu.
  Pozostaje wspólna pula wiedzy miasta i jeden aktywny projekt gracza. Dziennik nadal zapisuje
  miasto rozpoczęcia, bez położenia szkoły; historyczne akcje odtwarzają się według dotychczasowych
  reguł. Czasy badań oraz ten model puli wymagają dalszego porównania z działającą instalacją.

- [x] Stock i Trade mają pole Find oraz Order. Wyszukiwanie sprawdza widoczne nazwy towarów,
  ignoruje wielkość liter przez funkcje UTF-8 SDL i działa wspólnie z filtrami magazynu.
  Spacje na końcach zapytania nie blokują wyniku. Nie używa wewnętrznych identyfikatorów jako etykiet.
- [x] Cztery porządki obejmują oryginalną kolejność gry, nazwy, malejące zapasy i aktywny handel.
  Remisy rozstrzyga nazwa i identyfikator. Sortowanie zapasów reaguje na bieżący stan miasta,
  a sortowanie handlu używa własnych polityk lub ofert scenariusza w obcym mieście.
- [x] Wybrany towar pozostaje rozpoznawany po identyfikatorze, także przy zmianie ilości i sortowania.
  Zmiana kolejności przewija wybór do widoku. Utrata zapasu w filtrze In stock zachowuje
  nazwany kontekst wybranego towaru; po uzupełnieniu jego wiersz pojawia się ponownie.
- [x] Kliknięcie wiersza korzysta z towaru pokazanego w ostatnim renderze tego widoku.
  Zmiana ilości lub pojawienie się nowego wiersza między renderem a kliknięciem
  nie podmienia celu kliknięcia. Zmiana karty, miasta lub jawne otwarcie towaru
  unieważnia stary zestaw wierszy.
- [x] Kliknięcie Find lub Ctrl/Cmd+F przy kursorze nad panelem uruchamia wprowadzanie tekstu.
  Litery i skróty podczas edycji należą do wyszukiwarki, więc nie zmieniają ustawień mapy.
  Aktywny fokus i zaznaczenie całego zapytania są widoczne w polu.
- [x] Edycja obsługuje dopisywanie, Backspace usuwający pełny znak UTF-8,
  Ctrl/Cmd+Backspace do wyczyszczenia oraz Ctrl/Cmd+A do zaznaczenia całego zapytania.
  Kopiowanie, wycinanie i wklejanie obejmują całe zapytanie. Wklejone końce linii zamieniane są na spacje.
- [x] Zapytanie ma limit 128 bajtów. Zbyt długi pakiet tekstu jest odrzucany w całości,
  bez ucinania znaku UTF-8 lub niszczenia zaznaczonej wcześniejszej treści.
  Długi tekst pozostawia widoczną końcówkę i znacznik wpisywania.
- [x] Enter zatwierdza wyszukiwanie i wybiera pasujący towar, bez przechodzenia od razu do handlu.
  Kolejny Enter działa jak zwykłe przejście między zapasem a handlem i zachowuje zapytanie.
  Powtarzany Enter nie przełącza kart wielokrotnie. Strzałki i klawisze stron wybierają wyniki również podczas edycji.
- [x] Esc czyści zapytanie i kończy edycję, a x czyści filtr nazwy.
  Przytrzymanie Esc po wyczyszczeniu wyszukiwania nie przenosi gracza do menu.
  Zwolnienie klawisza oraz utrata fokusu okna porządkują ten stan.
- [x] Utrata fokusu okna, przejście do innego panelu i zamknięcie widoku zwalniają wejście tekstowe.
  Zmiana miasta czyści zapytanie. Jawny link do innego towaru usuwa kolidujący filtr,
  a przejście do pasującego elementu łańcucha zachowuje użyteczne wyszukiwanie.
- [x] Pusty wynik ma własny komunikat. Zapytanie ukrywające wybrany towar czyści wybór,
  żeby polecenia łańcucha nie dotyczyły niewidocznej pozycji. Puste wyszukiwanie
  ani samo zatwierdzenie tekstu nie składają zamówienia.
- [x] Wyszukiwanie i sortowanie są dostępne także w podglądzie obcego miasta.
  Przyciskami sterowania nadal zarządza sprawdzenie właściciela. Zapytania i kolejność
  są stanem interfejsu, bez zmian dziennika rozgrywki, cen, zapasów i polityk handlu.
- [x] CMake wymaga zainstalowanego SDL co najmniej 3.2, zgodnie z użytymi funkcjami UTF-8.
  Pozostaje dotychczasowe pobieranie przypiętej wersji SDL, jeśli kompatybilnego pakietu brakuje.
- [x] Release zbudowano bez nowych ostrzeżeń. CTest przeszedł, a kontrola formatowania diffu jest czysta.
  Tymczasowy test SDL przeszedł po 173 kontrole przy 1280×800 i 640×480, łącznie 346.
  Osobna regresja handlu przeszła 22 kontrole. Obejrzano render obu kart w obu rozmiarach.
  Testy używały przygotowanego stanu w pamięci, renderera programowego i izolowanego katalogu użytkownika.
  Programy kontrolne, zrzuty i dane gry pozostają poza repozytorium.

- [x] Magazyn i handel mają przyciski Producers oraz Consumers dla wybranego towaru.
  Producers otwiera zakłady wytwarzające towar, a Consumers zakłady zużywające go jako surowiec.
  Przejścia zachowują polityki handlu i nie tworzą decyzji w dzienniku.
- [x] Filtr odbiorców korzysta z rzeczywistych linii produkcji, obejmuje własne miasto
  i pomija powielone rekordy. Można go łączyć ze stanem zakładu, sortowaniem i Problems.
  Nagłówek Input z nazwą towaru odróżnia go od filtra Product. [x] czyści również tryb odbiorców.
- [x] Zbiorcze Pause matching i Run matching obejmują cały wynik filtra odbiorców.
  Sprawdzono wznowienie jednej logicznej przetwórni zapisanej w kilku rekordach,
  z pominięciem zakładów z cudzych pól oraz innych produktów.
- [x] Wybrany towar pozostaje nazwany nad listą magazynu, również po przewinięciu poza jego wiersz.
  Zmiana filtra magazynu czyści ukryty wybór, aby przyciski łańcucha nie dotyczyły niewidocznego towaru.
  Pusty wynik i brak wyboru pozostawiają te przyciski nieaktywne.
- [x] Góra/dół wybiera kolejne towary, Home/End pierwszy lub ostatni, PageUp/PageDown
  przesuwa wybór o liczbę widocznych wierszy. Wybrany towar jest przewijany do widoku.
  Nawigacja respektuje bieżący filtr i pomija nieużywane pozycje.
- [x] Enter przechodzi między zapasem i handlem wybranego towaru. Powtarzany Enter
  nie przełącza kart wielokrotnie. Klawisze działają przy kursorze nad panelem
  i nie zmieniają zoomu, zapasu ani progów handlu.
- [x] W obcym mieście pozostają dostępne zapasy i oferty scenariusza do oglądania.
  Przejścia do producentów i odbiorców oraz sterowanie własnymi politykami są chronione
  sprawdzeniem właściciela. Nawigacja nie udostępnia cudzych zakładów.
- [x] Wspólne otwieranie towaru obsługuje teraz klawiaturę oraz linki z kart produktów.
  Układ list pozostawia miejsce na nowe przyciski w magazynie i handlu.
  Zachowano dotychczasowe skróty na ikonach towarów i precyzyjne progi zakupów oraz sprzedaży.
- [x] Okna zapisu i dźwięku mają pierwszeństwo przed nawigacją list miasta i gracza.
  Ukryte listy nie przechwytują ich klawiszy.
- [x] Lokalna instrukcja `Languages/Eng/help/Amtsgericht.htm` potwierdza powiązanie sądu
  z ograniczaniem bandytów oraz konieczność wcześniejszego badania. W planie zapisano
  zależność od systemu bandytyzmu; nie dodano zastępczego wpływu na nastrój czy podatki.
- [x] Kompilacja release, pełny CTest i `git diff --check` przeszły. Tymczasowy test SDL
  przeszedł 126 kontroli przy 1280×800 i 126 przy 640×480. Osobna regresja wcześniejszego
  handlu przeszła 22 kontrole, w tym ustawianie progu i odtworzenie decyzji.
  Obejrzano render magazynu, handlu i filtra odbiorców. Dane i zrzuty zostały poza repozytorium.

- [x] Rozpoznawanie zasobów obejmuje teraz dojrzałe rośliny, aktywny wzrost, nieprzydatną
  żyzność i rośliny bez aktywnego cyklu wzrostu. Powielone rekordy są liczone raz.
  Pomiar stosuje zasięg, własność upraw, nawodnienie i przydatność zgodne z produkcją.
- [x] Waiting for growth odróżnia zwykłe oczekiwanie od braku zasobów. Ten stan ma spokojny
  kolor i nie jest problemem wymagającym naprawy. Przy dwóch produktach brak surowca
  lub pastwiska ma pierwszeństwo przed oczekiwaniem na wzrost drugiej linii.
- [x] Pomiar jest odczytywany z żywych rekordów po zbiorach. Drugi zakład korzystający
  z tego samego zasobu widzi rozpoczęte odrastanie. Wzrost trwa także przy pauzie produkcji.
  Test replay porównuje odtworzone pomiary z bieżącym stanem.
- [x] Resources otwiera kartę pól lub drzew zakładu. Pokazuje przydatne dojrzałe i rosnące
  zasoby, zerową żyzność, brak aktywnego wzrostu, modelowy wymóg pełnej wydajności
  oraz czas do najbliższego przydatnego dojrzewania. Liczba pól dla pełnej wydajności
  odpowiada glebie o żyzności 100%; nie jest obietnicą wydajności dla dowolnych pól.
- [x] Z karty można pokazać następny rosnący zasób lub wrócić kamerą do zakładu.
  Wskazanie zasobu zachowuje zoom. Przed przesunięciem kamery sprawdza aktualny typ,
  cykl wzrostu i własność pola. Usunięcie lub podmiana rośliny unieważnia wskazanie
  także przed następnym krokiem gospodarki.
- [x] Plant w karcie zasobów wybiera pasujące narzędzie z lokalnego menu budowy.
  Zachowuje blokady badań i poziomu rozwoju. Nie stawia pola ani nie pobiera opłaty
  podczas wyboru narzędzia. Dalsze sadzenie korzysta z istniejącego kliknięcia i przeciągnięcia.
  Esc anuluje narzędzie i pozwala wrócić do karty zasobów.
- [x] Back i Esc wracają z Resources do produktów, a potem do listy. Z poziomu Resources
  można również wstrzymać cały zakład. Starsze reguły bez pomiaru nie udostępniają fikcyjnych danych.
- [x] Pomiar współdzieli przejście po obiektach z istniejącą oceną surowców. Zbiór duplikatów
  obejmuje wyłącznie pasujące zasoby używane w zasięgu, bez indeksowania całego tła wyspy.
  Nie zmieniono ilości produkcji, kosztów ani wersji reguł zapisu.
- [x] Porównano lokalne instrukcje kamieniołomu i zakładów kamieniarskich z `Anlagen.dat`.
  Wydobycie nie potrzebuje towaru magazynowego. Zakłady obróbki zużywają odpowiednio
  kamień na cegły oraz surowy marmur na marmur. Test oryginalnych danych sprawdza
  12 obiektów wydobywczych i dwa zakłady obróbki. Karty wydobycia opisują surowiec jako złoże górskie.
- [x] Show route w karcie produktu pokazuje aktualną trasę wysłanego wozu, jej końce
  i pozostały czas. Podgląd korzysta z zapisanej drogi, w tym wysokości odcinków,
  i centruje widok bez zmiany zoomu. Hide route wyłącza podgląd.
- [x] Dopasowanie wozu rozróżnia wyspę, współrzędne, identyfikator zakładu i produkt.
  Nieaktualna dostawa ani wóz drugiego produktu nie otwierają trasy. Wybór nowego
  zakładu czyści inspekcję. Nawigacja nie zmienia decyzji ani czasu gry.
- [x] Poprawiono opisy stanu dla starszych reguł: nieobsługiwane przełączniki produkcji
  nie przedstawiają pracującego zakładu jako zatrzymanego.
- [x] Release zbudowano bez nowych ostrzeżeń. CTest przeszedł 25 471 sprawdzeń.
  Regresje obejmują wzrost, wspólny zbiór, żyzność, własność, duplikaty, brak zasobów,
  stare reguły, kolejność diagnoz, receptury wydobycia i replay.
- [x] Tymczasowy test SDL przeszedł po 98 kontroli przy 1280×800 i 640×480.
  Sprawdzono pomiary na przygotowanych polach z lokalnych danych, narzędzie sadzenia,
  blokadę ziół bez badań, powrót klawiaturą, usuwanie i podmianę zasobu oraz inspekcję
  przygotowanego zlecenia wozu. Obejrzano render kart zasobów i trasy w obu rozmiarach.
  Programy kontrolne, zrzuty i dane pomocnicze pozostały poza repozytorium.

- [x] Suppliers w szczegółach produktu otwiera zakłady wytwarzające jego surowiec w tym mieście.
  Lista uwzględnia oba produkty, zakłady zatrzymane i powielone rekordy, a brak dostawcy
  daje pusty wynik. Surowce naturalne nie otwierają fikcyjnej listy dostawców magazynowych.
- [x] Aktywny filtr produktu ma własny wiersz z nazwą i przyciskiem wyczyszczenia.
  Można go łączyć z sortowaniem i filtrami stanów. Zbiorcze polecenia nadal dotyczą całego
  wybranego wyniku. Zmiana miasta czyści ograniczenie produktu.
- [x] Lista i karta produktu pokazują czas do zaplanowanego odbioru przez wóz.
  Obliczenie rozróżnia wyspę, położenie zakładu, identyfikator i linię produktu.
  Wygasła dostawa nie pokazuje ujemnego odliczania. Bez zgodnego aktywnego zlecenia
  pozostaje ogólny stan odbioru. Czas pochodzi z bieżącego planu symulacji.
- [x] Końcowy test SDL przeszedł 70 kontroli przy 1280×800 i 70 przy 640×480.
  Rozszerzenie sprawdza filtr dostawcy i jego wyczyszczenie, drugi produkt, pusty wynik,
  brak nowych decyzji podczas nawigacji oraz izolację czasu odbioru między wyspami i produktami.
  Obejrzano render filtra i podzielonych przycisków. Kompilacja release i pełny CTest przeszły.

- [x] Symulacja zapisuje osobno dla obu produktów przyczynę przestoju z ostatniego kroku.
  Rozróżnia brak surowca magazynowego, zapas miejski poza zasięgiem i brak użytecznych zasobów.
- [x] Gospodarstwa rozróżniają dojrzałe pola o zerowej żyzności i brak użytecznego pastwiska.
  Kopalnia sygnalizuje wyczerpanie rozpoznanego płytkiego złoża. Są to faktyczne warunki
  istniejącej symulacji, bez zmiany tempa produkcji ani kosztów.
- [x] Odbiór towaru ma osobny stan: brak kontoru lub rynku w zasięgu, brak połączenia drogowego,
  oczekiwanie na odbiór i wóz w drodze. Pusty zapas i brak oceny przed pierwszym krokiem
  mają odrębne komunikaty. Stan jest ustalany po odbiorze i lokalnym zużyciu produktów.
- [x] Pauza zachowuje informację o odbiorze istniejącego zapasu. Towar nadal może odebrać wóz.
  Brak drogi nie jest przedstawiany jako zatrzymanie samej produkcji.
- [x] Filtr Problems obejmuje faktyczne problemy produkcji oraz nieosiągalny odbiór towaru.
  Można go łączyć z filtrami Working, Waiting i Stopped. Nieaktywna linia nie zgłasza
  przestoju produkcji, ale jej istniejący zapas może nadal wymagać drogi lub kontoru.
- [x] Przy częściowej pracy zakładu dwuproduktowego opis wskazuje problem drugiej linii.
  Brakujący surowiec magazynowy jest nazwany także w opisie zakładu.
- [x] Lista zakładów ma cztery porządki: nazwa, problemy na początku, malejący zapas lokalny
  i malejący postęp cyklu. Przy remisie używa nazwy i położenia. Sortowanie nie zmienia polityk.
- [x] Zaznaczenie zakładu jest przechowywane jako położenie i identyfikator obiektu.
  Zmiana kolejności nie przenosi go na inny budynek. Przewijanie stroną lub kółkiem
  przenosi wybór do widocznego zakresu, gdy poprzedni zakład pozostaje poza nim.
- [x] Góra/dół, Home/End i PageUp/PageDown wybierają zakład przy kursorze nad panelem.
  Enter centruje kamerę i otwiera istniejący panel budynku. Powtarzany Enter nie otwiera go ponownie.
- [x] Przycisk Details, spacja i prawy przycisk na wierszu otwierają szczegóły produkcji.
  Back wraca do listy, a Esc działa także przy kursorze nad mapą. Kółko nie przewija
  ukrytej listy podczas oglądania szczegółów.
- [x] Szczegóły pokazują oddzielne karty produktów z ikoną, stanem, surowcem, zapasem lokalnym
  i miejskim, postępem cyklu oraz stanem odbioru. Nagłówek identyfikuje zakład.
  Naturalne surowce mają czytelne nazwy zamiast identyfikatorów z pliku danych.
- [x] Każda linia ma osobny przełącznik. Górna pauza dotyczy całego zakładu.
  Zmiany korzystają ze wspólnej ścieżki decyzji i zachowują ustawienia drugiego produktu.
- [x] Kliknięcie zapasu produktu otwiera magazyn miasta z wybranym towarem przewiniętym do widoku.
  Link Trade input otwiera handel właściwym surowcem. Nawigacja nie składa zamówień,
  nie zmienia progów zakupu ani sprzedaży i nie dopisuje akcji do dziennika.
- [x] Powrót do karty Production zachowuje oglądany zakład. Zmiana miasta czyści szczegóły.
  Usunięcie zakładu zamyka nieaktualną kartę. Obce miasta nie udostępniają kontroli.
- [x] Starsze reguły bez przełączników pozostają tylko do odczytu. Wspólne obliczenie procentu
  cyklu pobiera postęp z właściwego miejsca dla wersji zapisu, zachowuje wartości przy pauzie,
  ogranicza widok do 0–100% i jest używane w liście, szczegółach oraz sortowaniu.
- [x] Diagnozy są danymi przejściowymi. Replay odtwarza je z tych samych warunków gospodarki.
  Test porównuje wynik odtworzonego dziennika z bieżącym stanem obu linii i transportu.
- [x] Kompilacja release i pełny CTest przeszły. Nowe regresje obejmują brak surowca i zasięgu,
  dostawę bezpośrednio od producenta, ciągłość drogi, wysłany wóz, pauzę, brak pastwiska,
  zerową żyzność, wyczerpane złoże, częściową produkcję i odczyt starszego postępu.
- [x] Tymczasowy test interfejsu przeszedł 59 kontroli przy 1280×800 i 59 przy 640×480.
  Zweryfikowano sortowanie, wybór, klawiaturę, szczegóły obu produktów, przełączniki,
  przejścia do magazynu i handlu, zapis decyzji i ochronę obcych miast.
  Obejrzano render listy, dwóch produktów i przetwórcy. Testy SDL używały renderera programowego.

- [x] Karta Production ma polecenia Pause matching i Run matching dla całego wyniku
  aktywnego filtra, również poza widoczną stroną. Zestaw zakładów jest ustalany przed zmianą,
  więc znikanie wierszy z filtra nie pomija kolejnych budynków.
- [x] Polecenia zbiorcze zachowują przełączniki obu produktów i postęp cyklu. Powielone rekordy
  są aktualizowane wspólnie. Nie zmieniają obcych miast ani starszych reguł bez kontroli produkcji.
  Przyciski są nieaktywne, gdy żaden pasujący zakład nie wymaga danej zmiany.
- [x] Dziennik otrzymuje osobną decyzję dla każdego zmienionego zakładu. Powtórzenie tej samej
  pauzy nie dopisuje akcji. Przy jawnej ścieżce zapisu plik jest publikowany raz po całej serii.
- [x] Wiersze produkcji pokazują procent ukończenia cyklu, osobno dla obu produktów,
  oraz zapas lokalny. Starsze reguły pobierają postęp ze swojej tabeli gospodarki.
  Wiersze są wyższe, a opis postępu ma większą czcionkę dla czytelności przy 640×480.
- [x] W tymczasowym teście interfejsu przeszło 29 kontroli przy 1280×800 i 29 przy 640×480.
  Sprawdzono serię decyzji w zapisanym pliku, replay, zmieniający się filtr, powtórzenie polecenia,
  duplikaty, dwa produkty, obce miasta i starsze reguły. Obejrzano render obu rozmiarów.
  Kompilacja release i pełny CTest przeszły. Dane testowe były przygotowane w pamięci,
  a zrzuty i program kontrolny pozostały w katalogu tymczasowym.
- [x] Miasto ma kartę Production z listą zakładów, nazwą, stanem i łącznym zapasem lokalnym.
  Powielone rekordy budynków są liczone raz. Filtry obejmują całość, pracujące, oczekujące
  oraz zatrzymane zakłady. Nieaktywna linia produktu nie oznacza pracującego zakładu.
- [x] Przycisk Pause/Run zmienia politykę z poziomu listy. Zapis decyzji korzysta z tego samego
  mechanizmu co panel budynku i zachowuje ustawienia pozostałych linii produkcji.
  Kliknięcie nazwy zakładu centruje kamerę i otwiera jego panel.
- [x] Ocena stanu produkcji jest wspólna dla listy i panelu pojedynczego budynku.
  W starszych regułach bez sterowania produkcją lista pozostaje dostępna do oglądania.
  Obce miasta nie udostępniają kontroli zakładów.
- [x] Home, End oraz PageUp/PageDown przewijają magazyn, handel i produkcję,
  gdy kursor znajduje się nad panelem miasta. Kółko i przyciski stron nadal obsługują listy.
- [x] Sprawdzono filtrowanie, powielone rekordy, pauzę i wznowienie, zapis decyzji i jej replay,
  otwarcie budynku z listy oraz ochronę obcych miast przy 1280×800 i 640×480.
  Render nowej karty produkcji został obejrzany.
- [x] Panel gracza ma karty Balance, Cities i Fleet. Ikona statystyk w Opcjach otwiera listę
  miast, a ikona bilansu prowadzi do finansów. Bilans zachowuje skarbiec, ludność, utrzymanie,
  sprzedaż mieszkańcom, handel i przepływ gotówki.
- [x] Lista własnych miast pokazuje ludność i sumę zapasów. Sortowanie jest dostępne według
  nazwy, liczby mieszkańców i tonażu zapasów. Pozycje UNUSED są wyłączone z sumowania.
- [x] Lista floty pokazuje wyłącznie własne statki z ładowniami. Wiersz zawiera nazwę, ładunek,
  pojemność i stan rejsu. Filtry obejmują całą flotę, statki bezczynne i statki obsługujące trasy.
  Zablokowana trasa i oczekiwanie mają osobne opisy.
- [x] Kliknięcie miasta lub statku centruje kamerę i otwiera jego panel. Listy obsługują kółko,
  strzałki stron oraz klawiaturę, gdy kursor jest nad panelem: góra/dół, PageUp/PageDown,
  Home/End i Enter. Pusty wynik filtra ma własny komunikat.
- [x] Sprawdzono pomijanie obcych właścicieli, sortowanie, filtry, bezpośrednią nawigację,
  dłuższą przygotowaną flotę, przewijanie i wybór klawiaturą przy 1280×800 oraz 640×480.
  Render kart bilansu, miast, floty i pustej listy został obejrzany.
- [x] Sadzenie pojedynczych pól pokazuje żyzność właściwą dla rośliny, gleby, studni i reguł zapisu.
  Obliczenie rozpoznaje zarówno fazę wzrostu, jak i dojrzałą uprawę. Lasy zachowują zwykły podgląd.
- [x] Przeciągany obszar upraw ma ocenę każdego pola. Kolor przechodzi od czerwonego dla 0%
  do zielonego dla 100%. Pasek pokazuje średnią, a panel zakres minimum–maksimum i liczbę
  pól z wynikiem 0%. Podsumowanie obejmuje pola zakwalifikowane do opłacenia i posadzenia.
- [x] Ocena obszaru jest odświeżana razem z planem sadzenia. Wyjście poza wyspę czyści dane,
  a anulowanie pozostawia teren i zasoby. Podgląd nie zmienia produkcji ani kosztu sadzenia.
- [x] Sprawdzono fazy wzrostu, klimat, glebę, studnie, cudzy teren, wodę i starsze reguły.
  W przygotowanym obszarze przejście od pola 0% do przeciągnięcia z polami 0% i 50%
  zweryfikowano przez zdarzenia myszy, render oraz anulowanie klawiszem Esc.
- [x] Nad podglądem planowanego gospodarstwa pojawia się pasek żyzności z wartością procentową.
  Obliczenie obejmuje średnią gleby własnego lądu w zasięgu poza miejscem pod budynek,
  studnie i reguły przydatności wyspy właściwe dla wersji zapisu.
- [x] Podgląd wyklucza wodę i cudze terytorium. Gleba pod istniejącymi przeszkodami
  pozostaje w próbce. Wskaźnik ocenia żyzność terenu, a liczba postawionych pól i dostępność
  miejsca nadal wpływają na rzeczywistą produkcję.
- [x] Wskaźnik reaguje na położenie i obrót. Znika przy drogach, kopalniach, dekoracjach,
  burzeniu i przeciąganiu obszaru. Reset podglądu usuwa poprzedni pomiar.
  Granice miasta i obiekty są rysowane pod wskaźnikiem.
- [x] Sprawdzono cztery obroty, wodę, brak własnych pól, studnie bez sumowania bonusów,
  przydatność 50% i 100%, niezgodny klimat, brak metadanych i wcześniejsze reguły zapisu.
  Przez ruch myszy zweryfikowano pasek 50% na przygotowanej wyspie w scenariuszu `single34.sze`.
- [x] Nowe rozgrywki używają reguł upraw w wersji 23. Wydajność specjalnych upraw uwzględnia
  klimat i `ANBAU`, tak jak informacje na dolnym pasku. Brak uprawy w zgodnym klimacie
  daje mnożnik 50%, obecność 100%, a niezgodny klimat 0%.
- [x] Nawodnienie poprawia żyzność gleby przed zastosowaniem mnożnika przydatności wyspy.
  Studnia nie podnosi limitu 50% do 100%. Zboże, len, ziemniaki i pozostałe zwykłe zasoby
  zachowują obliczenie gleby. Przy braku metadanych upraw albo klimatu stosowana jest żyzność gleby.
- [x] Poprawiono dopasowanie identyfikatora ziół w CP1252 do odczytanego `ANBAU` w UTF-8.
  Panel gospodarstwa podaje osobno maksymalną przydatność uprawy na wyspie.
- [x] Starsze dzienniki do wersji 22 odtwarzają wcześniejszą produkcję.
  Testy obejmują 972 kombinacje upraw, klimatu, wpisów, gleby i studni oraz rzeczywiste
  obliczenie postępu produkcji, zatrzymanie w niezgodnym klimacie i odtworzenie wersji 23.
- [x] Panel ustawień rozgrywki udostępnia przewijanie przy krawędzi, trzy prędkości przewijania,
  nazwy miast, granice, cienie i efekty wodne. Przełączniki używają lokalnych kamiennych
  wierszy i znaczników. Odpowiadające im skróty N, B, H i Y zapisują ten sam wybór.
- [x] Ustawienia mapy, aktywnej pomocy i dźwięku trafiają do `preferences.cfg`.
  Jeśli nowego pliku jeszcze nie ma, gra odczytuje wcześniejszy `audio.cfg`. Kolejna zmiana
  publikuje wspólny plik. Parametr startowego zoomu nadal ma pierwszeństwo.
- [x] Wyłączone przewijanie przy krawędzi zatrzymuje ruch kamery. Prędkości wynoszą 360,
  720 i 1080 jednostek ekranu na sekundę, skalowanych tak jak interfejs.
  Przytrzymanie klawisza przełącznika nie powoduje wielokrotnej zmiany.
- [x] Sprawdzono migrację dźwięku, ponowne uruchomienie, wszystkie opcje mapy, trzykrotną różnicę
  między skrajnymi prędkościami, pierwszeństwo nowego pliku oraz odczyt błędnych wartości.
- [x] F9 i przycisk szybkiego wczytania wybierają najnowszy poprawny szybki lub automatyczny
  zapis bieżącego scenariusza. Uszkodzone kopie są pomijane. Jawna ścieżka `--save` lub `--load`
  ma pierwszeństwo. Nazwa scenariusza wewnątrz pliku musi zgadzać się z bieżącą.
- [x] Ręczny zapis pod istniejącą nazwą wymaga drugiego Enter lub kliknięcia Save.
  Esc anuluje potwierdzenie i zachowuje pole nazwy. Zmiana tekstu albo zewnętrzna modyfikacja
  pliku wymaga nowego potwierdzenia. Zapis korzysta z publikowania kompletnego pliku.
- [x] Lista zapisów obsługuje Home, End, F6 do odświeżania i dwuklik do wczytania poprawnej pozycji.
  Odświeżenie zachowuje zaznaczony plik. Komunikaty zawijają się w panelu.
  Pliki bez dostępnej daty modyfikacji są pomijane podczas odczytu listy.
- [x] Sprawdzono pomijanie uszkodzonej kopii, odtworzenie 1200 sekund z automatycznego zapisu,
  pierwszeństwo jawnej ścieżki, anulowanie i ponowne potwierdzenie nadpisania, zmianę pliku
  zewnętrznie, nawigację listy, odświeżanie i dwuklik. Render potwierdzenia został obejrzany.
- [x] Handel miasta ma osobne kontrolki kupna i sprzedaży. Strzałki oraz kółko myszy zmieniają
  próg o 10 t, Ctrl o 1 t, Shift o 50 t, w zakresie 0–10 000 t. Środkowy przycisk włącza
  albo wyłącza wybraną politykę. Kupno i sprzedaż tego samego towaru pozostają wzajemnie wykluczające.
- [x] Dokładne progi handlu trafiają do dziennika. Powtórzenie niezmienionej wartości pomija
  dodatkowy wpis. Skróty ikon magazynu korzystają z tego samego mechanizmu zapisu.
- [x] Magazyn miasta ma filtry wszystkich towarów, niepustych zapasów i aktywnego handlu.
  W obcych miastach filtr handlu używa ofert ze scenariusza.
- [x] Ctrl z przecinkiem lub kropką przełącza własne miasta, centruje kamerę i otwiera ich panel.
  Lista zawija się w obie strony i pomija obcych właścicieli.
- [x] Sprawdzono dokładne progi 137 t, zmianę trybu kupno/sprzedaż, dolną granicę progu,
  filtry, nawigację miast i odtworzenie polityki z zapisu. Panel zweryfikowano na renderze.
- [x] Transport morski w nowych rozgrywkach wykorzystuje wszystkie ładownie. Limit dostawy
  jest liczony jako liczba ładowni × 50 t. Trasy z wersji 22 zapisują i odtwarzają większe
  zamówienia. Dzienniki wersji 1–21 zachowują ograniczenie zamówienia do 50 t.
- [x] Edytor trasy pokazuje zamówioną ilość i pojemność statku. Zwykła regulacja zmienia
  zamówienie o 10 t, Ctrl o 1 t, Shift o 50 t. Najmniejsza dostawa wynosi 1 t.
  Kliknięcie nazwy portu centruje na nim kamerę. Komunikaty rozróżniają brak towaru i miejsca.
- [x] Ręczny przeładunek z Ctrl przenosi 1 t, a z Shift wypełnia lub opróżnia dostępne
  ładownie. Panel pokazuje tonaż i całkowitą pojemność statku oraz opis sterowania.
- [x] Przecinek i kropka przełączają własne statki w obu kierunkach z zawijaniem listy.
  Wybór centruje kamerę, otwiera ładunek i usuwa wcześniejszy podgląd trasy oraz budynku.
  Klawisz odwrotnego ukośnika centruje kamerę na wybranym własnym statku.
- [x] Test dostawy 120 t obejmuje trzy ładownie, pełny cykl transportu i odtworzenie z zapisu.
  Zweryfikowano limity statków od 0 do 8 ładowni, odrzucanie przekroczonej pojemności,
  zgodność starszych dzienników i sterowanie flotą w scenariuszu `single39.sze`.
  W przygotowanym porcie testowym panel przeniósł 1 t z Ctrl, zapełnił cztery ładownie
  z Shift i wyładował całe 200 t z zachowaniem sumy zapasów.
- [x] Rozgrywka automatycznie zapisuje dziennik co 600 sekund czasu gry. Trzy kopie na scenariusz
  rotują w katalogu użytkownika `saves/auto` i są dostępne w karcie Wczytaj.
  Zapis korzysta z istniejącego mechanizmu publikowania kompletnego pliku.
- [x] Wczytanie synchronizuje termin następnego automatycznego zapisu. Otwarta lista zachowuje
  zaznaczoną pozycję podczas odświeżenia, a wpisywana nazwa zapisu pozostaje dostępna.
  Błąd zapisu zgłasza komunikat. Kolejna próba przypada na następny dziesięciominutowy okres.
- [x] Sprawdzono rotację, wczytanie dziennika z 600 sekundami rozgrywki, obecność trzech kopii
  na liście, zachowanie pola nazwy i wyłączenie automatycznych zapisów w przeglądarce scenariuszy.
- [x] Głośność muzyki i mowy, wyciszone kategorie oraz wyłączone utwory wracają po ponownym
  uruchomieniu. Preferencje trafiają do `audio.cfg` w katalogu użytkownika. Utwory są
  identyfikowane nazwą, więc zmiana kolejności playlisty zachowuje wybór.
- [x] Zapis preferencji następuje po zakończeniu regulacji z opóźnieniem 0,5 s i przy zamykaniu.
  Gotowy plik zastępuje poprzedni. Uszkodzone wartości są pomijane, pozostałe ustawienia
  nadal są odczytywane. Sprawdzono ponowne uruchomienie, ponowne włączenie utworu i kategorii
  oraz błędną zawartość pliku w osobnym profilu testowym.
- [x] Informacje o uprawach uwzględniają zapisane flagi `DISCOVER` i nowe odkrycia własnych statków.
  Odkrycie pozostaje po odpłynięciu i odtwarza się podczas odczytu dziennika zapisu.
  Płytka woda w prostokącie wyspy nie jest traktowana jak odkryty ląd.
- [x] Dolny pasek reaguje na obce miasto pod kursorem. Pokazuje pojemność domów z oznaczeniem
  `Max`, ponieważ symulacja prowadzi mieszkańców własnych miast. Kontekst miasta pozostaje
  dostępny po przejściu kursorem na licznik. Zmiany zabudowy odświeżają zapamiętaną wartość.
- [x] Testy odkrywania uwzględniają numery graczy, obce statki, przybrzeżną wodę i odtworzenie
  trasy z zapisu. Sprawdzono też pasek na rzeczywistej wyspie i obcym mieście w `single39.sze`.
- [x] Maksymalne zbliżenie w rozgrywce wzrosło z 40 do 52,9 w dwóch krokach kółka (40, 46, 52,9).
  Największe pole izometryczne ma około 106 pikseli szerokości. Na scenariuszu `single39.sze`
  potwierdzono działanie kółka, klawiatury, lupy i ustawienia startowego oraz teksturę
  morza przy maksymalnym oddaleniu.
- [x] Pięć stron Opcji korzysta ze wspólnej listwy kart wysuniętej nad mapę. Ekran główny ma
  piktogramy, a Wczytaj i Zapisz mają własne przyciski, listę z przewijaniem i pole nazwy
  w trybie zapisu. Usunięcie zaznaczonego zapisu wymaga osobnego potwierdzenia.
- [x] Muzyka pokazuje sześć pozycji playlisty, znaczniki włączonych utworów, suwak i odsłuch.
  Mowa pokazuje jedenaście kategorii z dokumentacji i ma niezależny suwak. Czynne są kategorie
  powiązane z wdrożonymi komunikatami. Grafiki i nagrania są odczytywane z instalacji.
- [x] Porównano render pięciu stron Opcji z załączonymi przykładami przy 1920×980 i sprawdzono
  sterowanie przy 640×480, w tym zapis, wczytanie, usunięcie zapisu testowego, przewijanie playlisty,
  wyłączenie wszystkich utworów i oddzielną głośność muzyki oraz mowy.
- [x] Dolny pasek pokazuje specjalne uprawy dla wszystkich sześciu klimatów. Zielony wskaźnik
  pokazuje 50% albo 100%, a podpowiedź używa nazwy z `WARE_ANBAU`. Sprawdzono półpełny wskaźnik
  przypraw i pełny wskaźnik wina na tej samej wyspie stepowej w scenariuszu `single34.sze`.
- [x] `a1503-tool waterways --records` pokazuje przydatność upraw i graczy, którzy odkryli wyspę.
  Potwierdzono przypisanie dolnych 16 bitów `DISCOVER` do numerów graczy.
- [x] Karta mowy działa z próbkami z lokalnej instalacji. Potwierdzono przypisania pożaru, zarazy,
  wyczerpania rudy i ukończenia badań. Alarmy i badania można wyciszać oddzielnie od muzyki.
- [x] Sprawdzono grę na scenariuszu z działającą szkołą. Ukończenie badań uruchamia komunikat,
  a wyciszenie kategorii przerywa bieżący komunikat i usuwa czekające z tej kategorii.
- [x] Odtwarzanie WAV z lokalnych katalogów `Music/discover` i `Music/normal`. Po utworach startowych
  zwykła playlista zapętla się. Muzyka wstrzymuje się po wyjściu z rozgrywki.
- [x] Panel muzyki w Opcjach i pod kartą nuty w zapisach. Lista utworów, poprzedni i następny utwór,
  pauza i głośność. Powrót z panelu muzyki zachowuje otwartą listę zapisów.
- [x] Test odtwarzania na plikach z instalacji i na krótkich próbkach testowych, w tym przewijania
  listy, przejścia między grupami, pomijania uszkodzonego pliku i startu przy braku muzyki.
- [x] Dolny pasek pokazuje koszt całego podglądu drogi, mostu lub sadzenia. Przy zakładaniu miasta
  porównuje dostępne materiały z ładunkiem statku, który może opłacić budowę.
- [x] W oknie zapisów Enter wykonuje akcję wybranej karty. Karta zapisu otwiera pole nazwy,
  a karta wczytywania otwiera wybrany zapis. Komunikat błędu pozostaje czytelny pod przyciskami.
- [x] Wskaźniki upraw reagują na rzeczywisty ląd pod kursorem. Prostokąt danych wyspy może zawierać otwarte morze.
- [x] Zoom mapy w rozgrywce od 6 do 40 (pole izometryczne ma od 12 do 80 pikseli szerokości).
  Granica oddalenia odpowiada progowi renderowania teksturowanego morza.
  Te same granice obowiązują dla kółka, klawiatury, lupy w panelu i ustawienia startowego.
  Gdy cały świat nie mieści się przy tym oddaleniu, Home ustawia najdalszy widok wokół obecnego środka.
- [x] Pełne grafiki z lokalnej instalacji w panelach budowy i zapisów, w tym kamienne karty, drewniane nagłówki
  oraz wykończenie dołu panelu z łańcuchem.
- [x] Pergamin minimapy, osobny lewy narożnik, obrys kamery i sześć przycisków. Część minimapy nad światem
  reaguje na kliknięcie i przeciąganie.
- [x] Osiem kategorii budowy z klikalnymi kartami po lewej. Ozdoby mają siatkę z pustym miejscem przed katedrą.
  Narzędzie rozbiórki ma osobną ikonę na dole.
- [x] Dolny pasek skarbca, materiałów, ludności własnego miasta pod kursorem, kosztu budowy i alertów.
  Na północnych wyspach wyświetla winorośl, chmiel i zioła lecznicze.
- [x] Porównanie paneli budowy i zapisów na renderach 1600×837 oraz 1920×1080.
  Sprawdzenie mniejszego okna 640×480, kart, minimapy i obsługi zapisu.
- [x] Odczyt załóg `CREW`, wartości `SLICE` i dodatkowych pól handlu `VK` i `EK`. Znaczenie części
  pól nadal jest w planie.
- [x] Odblokowanie budynków na podstawie progu mieszkańców w dowolnym własnym mieście.
- [x] Założenie miasta z ładunku pobliskiego statku i zgodność ze starszymi zapisami.
- [x] Rozszerzanie terytorium przez rynki oraz cofanie rozszerzenia przy ich rozbiórce.
- [x] Budowa i rozbiórka drewnianych oraz kamiennych pomostów narzędziem drogi, z zapisem i odtworzeniem.
- [x] Drewniane i ozdobne mosty nad krótkim przęsłem na jednej wyspie, z podglądem, rozbiórką i zapisem.
- [x] Badanie mostu kamiennego w szkole lub uniwersytecie, z odtworzeniem postępu z zapisu.
- [x] Rozbudowa kontoru do poziomów II i III na miejscu, z odtworzeniem z zapisu.
- [x] Lokalne zapasy produkcji, odbiór przez kontor lub rynek i odbiór surowca w zasięgu warsztatu.
- [x] Sprawdzenie reguły rozbiórki. Materiały wydane na budowę nie są zwracane.
- [x] Sprzedaż mieszkańcom przez stragany i karczmy, ceny z premiami klimatycznymi i bilans dochodów.
- [x] Wymaganie odpowiedniego pola uprawnego lub drzewa w zasięgu producenta, z odtworzeniem z zapisu.
- [x] Odbiór towarów przez rynek lub kontor po ciągłej drodze, także przez mosty.
- [x] Czas kursów wozów po drogach, limit ładunku i odtwarzanie kursów z zapisu.
- [x] Animowane wozy na mapie izometrycznej, poruszające się po trasach kursów.
- [x] Tempo gry ×8 pod klawiszem 4 i w opcjach.
- [x] Dojrzewanie zasianych pól i tempo produkcji zależne od liczby dojrzałych pól w zasięgu.
- [x] Sprzedaż alkoholu w karczmie bezpośrednio z zapasu pobliskiego producenta.
- [x] Przewijanie przy krawędziach widoku, przeciąganie po minimapie i klikalny lewy róg nad mapą.
- [x] Kursy tragarzy, własny zapas alkoholu w karczmie i wznowienie dostawy po wczytaniu.
- [x] Rysowanie odcinka drogi przeciągnięciem, z podglądem kosztu i przeszkód, oraz przycisk burzenia.
- [x] Zbiory i wycinka z odrastaniem surowców, wspólnymi zasobami w zasięgu i odtworzeniem z zapisu.
- [x] Czyszczenie roślin i dróg prostokątem oraz usuwanie pojedynczych roślin.
- [x] Wypas owiec i bydła, dwa produkty małego gospodarstwa i dojrzewanie zasadzonego lasu.
- [x] Pauza zakładu i przełączniki produktów małego gospodarstwa, z odtworzeniem ustawień z zapisu.
- [x] Sadzenie pól i lasu prostokątem z podglądem kosztu.
- [x] Podpowiedź anulowania podczas rysowania drogi i skrótowa instrukcja sadzenia obszarowego.
- [x] Ikony i ilości materiałów w kosztorysie wybranego budynku.
- [x] Sprawdzenie miejsc `CREW`, obrotów punktu `SLICE` dla budynków prostokątnych i porównanie
  parametrów `VK`/`EK` z zapasem miasta we wszystkich 55 scenariuszach.
- [x] Podgląd kursu i celu wybranego statku na mapie oraz zatrzymanie jego animowanej pozycji na pauzie.
- [x] Odczyt znaczników `HIRSCH` i animowane jelenie na wyspach Nord w scenariuszach z tymi danymi.
- [x] Strona **Saved games** w Opcjach.
- [x] Wspólna lista szybkich i ręcznych zapisów z folderu gry.
- [x] Kolejność zapisów według ostatniej modyfikacji.
- [x] Nazwa scenariusza i czas rozgrywki przy każdym zapisie.
- [x] Przewijanie listy i wybór zapisu myszą oraz klawiaturą.
- [x] Ręczny zapis z nazwą wpisywaną w grze, także z polskimi znakami.
- [x] Ochrona przed ponownym użyciem nazwy ręcznego zapisu.
- [x] Oznaczenie uszkodzonych plików i zapisów bez dostępnego scenariusza.
- [x] Zapis składa się w pliku tymczasowym i trafia na miejsce po ukończeniu zapisu.
- [x] Wczytanie wybranego pliku z listy oraz zachowanie obsługi F5 i F9.
- [x] Edytor szlaku handlowego między dwoma własnymi miastami.
- [x] Cykliczne kursy, dokładny rozładunek zabranej partii i oczekiwanie na zapas, miejsce lub kontor.
- [x] Zatrzymanie automatu, przejęcie sterowania ręcznym kursem i wznawianie rejsu z zapisu.
- [x] Osobne zakładki przeglądu miasta, magazynu i handlu.
- [x] Pełne przewijane listy towarów oraz ustawienia kupna i sprzedaży wybranego towaru.
- [x] Panel domu z warunkami awansu, stanem potrzeb w mieście i zasięgiem usług dla danego domu.
- [x] Bilans faktycznych wpływów i wydatków operacyjnych oraz handlowych w ostatnich 60 sekundach gry.
- [x] Nazwa `a1503` w aplikacji, launcherze, narzędziu i dokumentacji.
- [x] Skrócenie README i przeniesienie historii zmian, planu oraz szczegółów do dokumentacji rozwoju.

- [x] Automatyczne odtworzenie konfiguracji kompilacji po przeniesieniu katalogu projektu.
- [x] Przewijane zakładki ładowni i magazynu statku z nazwami towarów, ilościami i informacją o przeładunku.
- [x] Ikony skarbca i mieszkańców oraz przyciski pauzy i tempa na pasku stanu.
- [x] Badanie tkalni w szkole lub na uniwersytecie, blokada budowy i odtwarzanie postępu z zapisu.

- [x] Odczyt miejsc górniczych i znaczników wystąpień z danych wyspy. Przegląd na mapie pod
  klawiszem M i w narzędziu diagnostycznym.
- [x] Badanie dużej kopalni rudy, odblokowanie obu wariantów i odtworzenie postępu z zapisu.

- [x] Budowa kopalni rudy na oznaczonych stokach, z automatycznym obrotem i podglądem stanowisk.
- [x] Rozbudowa małej kopalni na miejscu, z zachowaniem zapasu i odtworzeniem z zapisu.

- [x] Piesi w miastach, z trasami po połączonych drogach i mostach oraz aktualizacją po zmianach zabudowy.
- [x] Zwierzęta dobrane do sześciu klimatów i wieloryby przy pozycjach z `OCCUR`.
- [x] Rysowanie postaci otoczenia razem z obiektami według głębokości, z obsługą pauzy i tempa gry.

- [x] Badania studni, głębokiej studni, straży pożarnej i biblioteki. Panel z trzema stronami tematów i wymaganiami.
- [x] Odczyt `FRUCHTBAR`, plony zależne od żyzności i nawadnianie w zasięgu studni.
- [x] Rozbudowa studni na miejscu i jednorazowy bonus biblioteki do limitu wiedzy w miastach gracza.
- [x] Odtwarzanie nowych badań i rozbudowy ze stanu zapisu w wersji 15.

- [x] Pożary domów, rozprzestrzenianie między sąsiadami, ubytek mieszkańców i wypalanie budynków.
- [x] Automatyczne wyjazdy straży pożarnej, gaszenie i powrót załogi z uwzględnieniem przeszkód.
- [x] Alarm, przejście do pożaru pod klawiszem F i odtworzenie akcji straży z zapisu w wersji 16.

- [x] Odczyt `ENTRANCE` i `WALKMASK` oraz obliczanie dojść po obrocie budynku.
- [x] Podgląd dojść na mapie pod klawiszem I i obrót projektowanego budynku przy Ctrl.
- [x] Trasy wozów, tragarzy i straży przez dostępne wejścia w zapisach od wersji 17.
- [x] Odczyt `FIREPOS` i umieszczanie efektów ognia na zapisanych punktach budynku.

- [x] Dojścia mieszkańców do straganów, karczm i usług przez dostępne wejścia, z uwzględnieniem
  przeszkód i kierunku mostów. Nowe reguły sprzedaży i obsługi obowiązują od wersji zapisu 18.
- [x] Panel domu odróżnia brak placówki, zbyt daleką placówkę i zablokowane dojście. Aktualizuje
  dostępność po zmianach zabudowy także na pauzie.
- [x] Odczyt 11 zestawów `PreisLevel` i polecenie `a1503-tool prices` do porównania ich z ceną
  bazową i premiami klimatycznymi.

- [x] Badania lekarza i szybszego leczenia oraz odblokowywanie plantacji i pól ziół leczniczych.
- [x] Choroby mieszkańców, leczenie z wykorzystaniem ziół i dojść do domów oraz komunikaty w grze.
- [x] Odtwarzanie chorób i leczenia w zapisie w wersji 19.

- [x] Klawisz J przechodzi kolejno między chorymi domami. Licznik reaguje na rozbiórkę również na pauzie.
- [x] Raport wyspy pokazuje pola `WHALE`, rozkład słów `HIRSCH` oraz odległość wystąpienia górniczego
  od najbliższego stanowiska.
- [x] Raport scenariusza wypisuje każdego gracza i miasto raz. Wiersze `VK` i `EK` zawierają też
  stan magazynu odpowiadający towarowi.

- [x] Weryfikacja dziennika zapisu z numerem wiersza, kontrolą nagłówka scenariusza, zakresu ID
  obiektu i dodatkowych argumentów.
- [x] Obsługa komentarzy i pustych wierszy w zapisie z zachowaniem ścieżek zawierających spacje.
- [x] Raport zapisu z wersją, scenariuszem, łącznym czasem i liczbą akcji.
- [x] Scalanie sąsiednich `wait` przy zapisie i na żądanie w CLI, z zachowaniem limitu pojedynczej akcji.
- [x] Wersja reguł obok czasu w przeglądarce zapisów.
- [x] Obsługa znacznika UTF-8 BOM i osobny komunikat o nieobsługiwanej wersji.
- [x] Domyślne zaznaczenie najnowszego zapisu, który można wczytać.
- [x] Raport typów zestawów, surowych wartości `ANIM` i formatów sprite'ów oraz cieni.
- [x] Rozkład czasu klatki w zestawach animowanych.
- [x] Osobne liczby sprite'ów i cieni dla każdego poziomu zbliżenia.
- [x] Raport zestawów grafik odwołujących się do brakujących palet.
- [x] Raport wyspy z poziomami wysokości, rozkładem obrotów tekstur i rozróżnieniem dwóch zapisów morza.

- [x] Końcowa klasyfikacja sondowania według odległości, remisów, współdzielonych stanowisk,
  klimatu i zakresu surowej wartości.
- [x] Płytki zapas rudy na jednoznacznie przypisanym stanowisku w wersji zapisu 20.
- [x] Rozliczenie zapasu w chwili wyprodukowania tony oraz zatrzymanie małej kopalni po wyczerpaniu.
- [x] Kontynuacja produkcji z głębokiego złoża w dużej kopalni.
- [x] Zachowanie stanu stanowiska przy rozbiórce, odbudowie i rozbudowie.
- [x] Odtwarzanie zapasu poprzez historię gry i zachowanie dotychczasowych reguł w starszych zapisach.
- [x] Komunikat, zapis automatyczny przy skonfigurowanym pliku i wpis w logu po wyczerpaniu zapasu.
- [x] Klawisz K przechodzi między wyczerpanymi małymi kopalniami gracza.
- [x] Czerwone znaczniki wyczerpanych stanowisk i pozostały zapas pod kursorem w przeglądzie M.
- [x] Ilość rudy w podglądzie budowy oraz stan wydobycia w panelu kopalni.
- [x] Informacja o wyczerpanych kopalniach na stronie przeglądu miasta.
- [x] Rozbudowa małej kopalni przyciskiem w jej panelu.
- [x] Podgląd kosztów rozbudowy i komunikaty o brakującym badaniu lub materiałach.
- [x] Obsługa rozbudowy z panelu według obrotu kopalni na mapie, z zapisem akcji budowy.
- [x] Osobny alert zatrzymania małej kopalni przy zachowaniu zapisu zdarzenia także dla dużej.
- [x] Wynik przypisania wystąpienia i odległość od stanowiska w raporcie wyspy.
- [x] Raport zbiorczy `deposits` dla pliku lub katalogu z rozkładami według klimatu i surowych pól.
- [x] Porównanie kotwic, obrotów i powiązań dla kopalń już ustawionych w scenariuszu.
- [x] Szczegółowy raport złóż z położeniem wyspy, współrzędnymi wystąpienia i obrotem stanowiska.
- [x] Oś czasu dziennika zapisu przez `save --timeline`.

- [x] Budowa północnego i południowego kamieniołomu na oznaczonym stoku.
- [x] Kopalnia soli na stanowiskach w tundrze i na północy.
- [x] Oba warianty kopalni złota na stanowiskach w dżungli i stepie.
- [x] Kopalnia kamieni szlachetnych na stepie.
- [x] Oba warianty kamieniołomu marmuru na północy.
- [x] Odróżnienie stanowiska bez wystąpienia od stanowiska w niewłaściwym klimacie.
- [x] Nazwa wymaganego klimatu w komunikacie budowy.
- [x] Automatyczne ustawianie obrotu oraz wybór odpowiedniego znacznika pod kursorem.
- [x] Osadzenie obiektu na najniższym polu obrysu z zachowaniem skał.
- [x] Widoczne szare znaczniki odrzuconych stanowisk przy wyborze miejsca pod kopalnię.
- [x] Zachowanie niezależnego zapasu płytkiej rudy podczas wydobycia innych surowców.
- [x] Odbudowa kopalń i kamieniołomów według ich oryginalnego położenia i obrotu w scenariuszu.
- [x] Osobne oznaczenia stanowisk znanych z gotowych scenariuszy w przeglądzie M.
- [x] Filtr surowca pod Shift+M.
- [x] Wersja zapisu 21 i zgodność odtwarzania starszych historii.
- [x] Raport dostępności stanowisk dla poszczególnych surowców według klimatu.
- [x] Porównanie kopalń ze scenariuszy z regułami modelu i osobne liczenie oryginalnych stanowisk.
- [x] Lista potencjalnych surowców przy każdym stanowisku w `deposits --sites`.
- [x] Eksport mapy stanowisk do PNG z orientacją znaczników i rozróżnieniem surowych wystąpień.
- [x] Walidacja wymiarów obrazu oraz obliczanie indeksów pikseli bez przepełnienia typu `int`.

- [x] Rozróżnienie ruchu maszyn, nakładek produkcyjnych i drugiej flagi wieży w trybach `ANIM`.
- [x] Ruch maszyn młyna i dużej kopalni w czasie pracy oraz nieruchoma klatka podczas przestoju.
- [x] Wygaszanie dymu i nakładek warsztatów przy braku surowca.
- [x] Natychmiastowa reakcja animacji na ręczną pauzę produkcji.
- [x] Uwzględnianie pracy drugiej linii na podstawie stanu symulacji.
- [x] Druga flaga wieży zależna od wpisu załogi w scenariuszu.
- [x] Zegar rozgrywki steruje animacją bliskiego widoku i zatrzymuje ją na pauzie.
- [x] Stały obraz maszyn i bez dymu w buforowanych dalekich widokach rozgrywki.
- [x] Podgląd assetów pokazuje pełne cykle animacji bez warunków produkcji.
- [x] G zatrzymuje lub wznawia animację w przeglądarce map.
- [x] Shift+G ustawia następną próbkę czasu o 50 ms później.
- [x] Podgląd pokazuje wybrany czas i wskazówkę o zbliżeniu.
- [x] Wspólny dekoder RLE dla koloru, surowej głębi i krycia.
- [x] Eksport głębi sprite’a z zachowaniem krycia każdego piksela.
- [x] Eksport map krycia także dla sprite’ów bez głębi i dla cieni.
- [x] Odczyt surowych danych sprite’a postaci i eksport kanałów wybranej akcji.
- [x] Raport liczby pokrytych pikseli, zakresu i liczby różnych wartości.
- [x] Opcjonalny histogram surowych wartości kanału.
- [x] Raport granic pokrycia i kadrowanie PNG z nową pozycją punktu zaczepienia.
- [x] Skalowanie kontrastu mapy głębi przy eksporcie, z zachowaniem surowego histogramu.
- [x] Walidacja indeksów, akcji i opcji eksportu kanałów.
- [x] Raport `graphics --modes` z nazwą zestawu, surową wartością i regułą odtwarzania a1503.

- [x] Trasy wieloryba do wszystkich osiągalnych punktów z danego rekordu.
- [x] Pomijanie powtarzających się punktów i punktów poza wodą.
- [x] Naprzemienne rejsy do zarejestrowanych punktów z powrotem do wspólnego początku.
- [x] Lokalna trasa zapasowa przy braku osiągalnych celów.
- [x] Obsługa niepełnego terenu i próbkowanie nieruchomej pozycji bez dzielenia przez zero.
- [x] Jawne typy aktorów otoczenia i powiązanie zwierząt z indeksem rekordu źródłowego.
- [x] Podgląd tras na mapie pod klawiszem V z kolorami i oznaczonymi celami.
- [x] Osobne oznaczenie tras alternatywnych i licznik widocznych aktorów.
- [x] Filtr pieszych, zwierząt lądowych i wielorybów pod Shift+V.
- [x] Raport `ambient` z licznikami dla pliku wyspy i wbudowanych wysp scenariusza.
- [x] Szczegółowy raport wszystkich odcinków z wysokościami i czasem przejścia.
- [x] Porównanie surowych współrzędnych, przesunięć i odwołań z zaplanowaną trasą.
- [x] Liczniki pustych przesunięć i obserwacja powiązania wartości 65535 z zerowym przesunięciem.

- [x] Zachowanie surowego bajtu koloru `HEAD[76]`, także dla nierozpoznanych wartości.
- [x] Surowy bajt koloru oraz numer miasta w raporcie scenariusza.
- [x] Porównanie rozmiaru świata i położenia, rozmiaru oraz klimatu wbudowanych wysp.
- [x] Porównanie ścieżek i zapisanych wartości odwołań do wysp.
- [x] Porównanie metadanych graczy, ich złota i koloru.
- [x] Wykrywanie dodanych lub usuniętych miast oraz zmian nazwy i położenia.
- [x] Dopasowanie powtarzających się numerów miast po współrzędnych świata.
- [x] Filtr pojedynczego gracza i numeru miasta w `scenario-diff`.
- [x] Liczenie pól utraconych i przyłączonych w terytorium miasta.
- [x] Porównanie indeksów `WARETYPE` i zestawienie zmian zapasów według nazw towarów.
- [x] Porównanie surowych list `VK` i `EK` ze stanem magazynu danego towaru.
- [x] Porównanie rekordów budynków według kotwicy i wykrywanie niejednoznacznych kluczy.
- [x] Porównanie numerów magazynu `KONTID` i surowych bitów `SLICE`.
- [x] Porównanie numerów, figur i słów zagnieżdżonych członków załóg.
- [x] Podgląd kotwic `SLICE`, `CREW` i `KONTID` pod klawiszem L z wartościami pod kursorem.

- [x] Galeria grafik w menu: lista plików `.tex` z filtrem, siatka miniatur tekstur i powiększenie wybranej.
- [x] Otwarte morze z teksturą wody w całym świecie i statki omijające plaże.

- [x] Odczyt bloków `FLUESSE` z wysp i scenariuszy.
- [x] Zachowanie obrotu, wysokości i licznika każdego elementu wody.
- [x] Pomijanie całego uszkodzonego bloku dekoracji z zachowaniem pozostałych danych wyspy.
- [x] Licznik odrzuconych bloków `FLUESSE` w raporcie.
- [x] Rozróżnienie rzek, przyboju i nierozpoznanych identyfikatorów.
- [x] Ciągła powierzchnia rzek wyznaczana przez koryto, z przejściem w wodę przy ujściu.
- [x] Ciągły odpływ z koryta przez płyciznę do morza, a na wyspach z zamkniętym ujściem do zbiornika.
- [x] Ruch nurtu w dół odcinka według mapy wysokości i kolejności odpływu, także na zakrętach.
- [x] Rozdział nurtu z jednego dopływu na kilka ujść, także przy odnogach o różnych długościach.
- [x] Rozpoznawanie płytkiego ujścia i kierunek nurtu od gór do obu ujść na wyspie `N_256x256_0006_2B`.
- [x] Piana kaskad, bystrzy i przyboju ograniczona do powierzchni wody, pod skałami i roślinnością.
- [x] Ruch wspólnej tekstury morza i płycizn, pulsowanie krycia przy brzegu i przybój w różnych fazach.
- [x] Animowana półprzezroczystość wieloryba, z powierzchnią morza widoczną przez jego sylwetkę.
- [x] Półprzezroczysta warstwa wody nad dnem płycizn i teksturowane morze poza prostokątem wyspy w podglądzie.
- [x] Przybój z maską piany, sprawdzony na dwóch klatkach animacji.
- [x] Sprawdzenie zrzutów rzeki, ujścia i płycizn z bliska, po obrocie kamery i w dalekim widoku.
- [x] Sprawdzenie pola widzenia na wyspie polarnej i w scenariuszu oraz przełącznika Y przy obu poziomach szczegółowości.
- [x] Animowany przybój przy pozycjach z pliku.
- [x] Oddzielna warstwa ozdobna bez kolizji z budową i statkami.
- [x] Przełączanie efektów klawiszem Y także w buforowanych dalekich widokach.
- [x] Podgląd pozycji z rozróżnieniem typów pod Shift+Y.
- [x] Odczyt identyfikatora, obrotu i wysokości elementu pod kursorem.
- [x] Odczyt listy `ANBAU` z CP1252.
- [x] Odczyt surowego pola `DISCOVER` i zestawienie jego bitów.
- [x] Odczyt surowego pola `KONTORID` oraz porównanie z numerami magazynów miasta.
- [x] Zbiorcze liczby rzek i przyboju w raporcie `waterways`.
- [x] Rozkład obrotów według identyfikatora i zakres wysokości.
- [x] Raport rekordów wody z kotwicą, obrotem, wysokością i licznikiem.
- [x] Liczba wpisów `FLUESSE` przy każdej wbudowanej wyspie w raporcie scenariusza.
- [x] Topograficzny eksport PNG z położeniem i obrotem znaczników przez `--water`.
- [x] Porównanie elementów `FLUESSE` w dwóch scenariuszach, także przy tej samej liczbie rekordów.
- [x] Porównanie `ANBAU`, `DISCOVER` i `KONTORID` między scenariuszami.
- [x] Weryfikacja typów i liczby zapisanych elementów w 464 plikach wysp i 50 scenariuszach.

- [x] Wczytywanie dowolnej pary sprite’ów z pliku obiektów przez ID, zestaw, klatkę i zbliżenie.
- [x] Wspólna płaszczyzna porównania oparta na punktach zaczepienia.
- [x] Przesuwanie drugiego sprite’a w obu osiach, także o ujemne odległości.
- [x] Podawanie rozmiaru płaszczyzny i położenia jej początku względem pierwszego punktu zaczepienia.
- [x] Wariant malarski z drugim sprite’em na wierzchu.
- [x] Alternatywna kompozycja z niższą głębią z przodu.
- [x] Alternatywna kompozycja z wyższą głębią z przodu.
- [x] Zachowanie kolejności malarskiej przy remisie i braku głębi.
- [x] Mieszanie kolorów z uwzględnieniem częściowego krycia i zachowaniem kanału alfa.
- [x] Klasyfikacja pokrycia pikseli i kolory klas w masce.
- [x] Liczniki rozstrzygnięć Z, remisów, braku Z i częściowej przezroczystości.
- [x] Porównanie liczby zmienionych pikseli z kolejnością malarską.
- [x] Korekta poziomu głębi drugiej warstwy przez `--bias`.
- [x] Porównanie surowej głębi jako bajtu ze znakiem przez `--signed`.
- [x] Histogram surowych różnic Z z zachowaniem wartości niezależnie od trybu porównania.
- [x] Sonda `--pixel` pokazująca RGBA i wartości Z obu źródeł.
- [x] Raport bez eksportu obrazu i czteropolowy eksport PNG.
- [x] Walidacja indeksów, opcji, zgodności kanałów i rozmiaru płaszczyzny.
- [x] Weryfikacja dwóch interpretacji Z na parze domu i elementu rzeki z lokalnych danych.
- [x] Weryfikacja częściowo przezroczystej nakładki dymu bez kanału Z.

## Następne kroki

Pytania wymagające działającej gry lub ręcznego sprawdzenia okna są na [liście do sprawdzenia](DO_SPRAWDZENIA.md).
Czytelność stoczni i badań w 640×480 poprawiono i sprawdzono na renderach programowych oraz Metal.
Pozostaje ręczne przeklikanie całego okna i porównanie zachowania z działającą instalacją.

1. Miasta: potwierdzić funkcję punktu `SLICE` i znaczenie parametrów `VK`/`EK` na zapisach
   porównawczych oraz sprawdzić bajt koloru w działającej instalacji oryginalnej gry.
2. Postaci w ruchu: ustalić, do czego odnoszą się identyfikatory `WHALE`, oraz zasady pojawiania się zwierząt.
3. Zestawy grafik: porównać zachowanie wartości `ANIM` 256 i 512 z działającą instalacją.
   Ustalić jak używać głębi pikseli (`Z`) przy nakładaniu sprite’ów, w tym w warstwie wodnej.
4. Ustalić prawdziwą skalę wysokości, teksturę morza, znaczenie bajtów krycia i orientację świata.
   Porównać prędkość nurtu, wygląd wodospadów oraz połysk i krycie morza z działającą instalacją.
5. Sąd: wdrożyć system bandytyzmu i badanie przed dodaniem działania budynku.
   Lokalna instrukcja wiąże go z ograniczaniem częstotliwości bandytów, a nie z bezpośrednim
   zwiększaniem podatków czy nastroju. Potwierdzić jego parametry w działającej instalacji.
   Dostęp szkoły do tematów uniwersyteckich jest sprawdzany według zasięgu; pozostają dalsze
   tematy, porównanie puli wiedzy i równoległości badań oraz zapis bieżącego stanu świata.
6. Ustalić, kiedy gra stosuje poszczególne wartości `PreisLevel`, na podstawie porównania cen sprzedaży.
7. Górnictwo: potwierdzić znaczenie flag, typy i przypisania złóż oraz sposób ich odkrywania
   na zapisach porównawczych.
8. HUD: ustalić rzeczywistą liczbę mieszkańców obcych miast i dokładny zasięg rozpoznawania
   wyspy przez statek. Obecnie pasek używa pojemności domów obcego miasta i zasięgu 12 pól.
   Flagi `DISCOVER` i odkrycia odtworzone z tras sterują informacjami o uprawach.
   Produkcja uwzględnia przydatność od wersji 23. Przy wdrażaniu
   kolejnych zdarzeń rozszerzać zestaw potwierdzonych komunikatów mowy.

9. Produkcja: porównać pełny cykl wzrostu i zbiorów oraz zachowanie sadzonek zapisanych
   w scenariuszu z działającą instalacją. Obecne pomiary opisują faktyczne reguły silnika.
   Klasyfikację kamieniołomów i obróbki sprawdzono w lokalnej instrukcji oraz danych.
   Symulacja nie ma limitu magazynu lokalnego, więc nie zgłasza jego przepełnienia.
   Diagnozy, zasoby i wzrost, sadzenie, podgląd trasy odbioru, sortowanie, klawiatura
   oraz nawigacja po dostawcach są już dostępne.

10. Listy towarów: wyszukiwanie, sortowanie, edycja UTF-8 i ochrona kliknięć przy zmianie
    kolejności są dostępne. Sprawdzić natywne wklejanie i wprowadzanie tekstu na Windows/CrossOver;
    obecne automatyczne testy interfejsu korzystają z programowego renderera SDL na macOS.

11. Flota: diagnostyka, ETA, filtr Attention i sortowanie są dostępne. Szlak ma wiele portów, towarów
    i akcji (wersja 25), prędkość zależy od typu i ładunku (wersja 26), a stocznie budują statki
    handlowe (wersja 27). Założenia tych wersji wymagają potwierdzenia według listy do sprawdzenia.
    Pozostają: okręty wojenne i działa (badania, odlewnia, walka), naprawa, sprzedaż i zatapianie
    statków, towary pływające po wyrzuceniu, limit liczby statków, komunikat głosowy o gotowym statku,
    przesuwanie boi, handel z innym graczem według umów i szlaki lądowe zwiadowców.
    Testy interfejsu korzystają z programowego renderera SDL na macOS.

## Przegląd produkcji

Z kart Stock lub Trade wybierz towar i użyj Producers albo Consumers, aby obejrzeć
własnych producentów lub odbiorców. Input nad listą oznacza filtr surowca zużywanego
przez zakłady, a Product filtr produktu. Nawigacja nie zmienia zamówień ani progów.
Strzałki, Home/End i PageUp/PageDown wybierają towar; Enter przełącza jego zapas i handel.

Find lub Ctrl/Cmd+F otwiera wyszukiwanie po nazwie. Order przełącza kolejność gry,
alfabetyczną, według ilości zapasu i aktywnego handlu. Szukanie łączy się z filtrami magazynu.
Podczas wpisywania Enter zatwierdza zapytanie; dopiero następny przechodzi do handlu lub zapasu.
Esc czyści zapytanie i kończy wpisywanie, x czyści filtr, a kliknięcie poza polem pozostawia
wyniki i zwalnia klawiaturę. Działają Backspace, Ctrl/Cmd+Backspace oraz Ctrl/Cmd+A/C/X/V.
Limit zapytania wynosi 128 bajtów UTF-8. Sortowanie i wyszukiwanie nie zmieniają decyzji handlowych.

W panelu własnego miasta wybierz Production. Order przełącza kolejność, a Problems zawęża
wynik do problemów wykrytych w ostatnim kroku gospodarki. Pause matching i Run matching
obejmują cały wynik filtra, również zakłady poza widoczną stroną. Wiersz rozdziela pracę
zakładu od możliwości odebrania gotowych towarów.

Przy kursorze nad panelem wybieraj wiersz strzałkami, Home/End i PageUp/PageDown.
Enter otwiera budynek na mapie. Details, spacja lub prawy przycisk myszy otwierają karty
jego produktów. W szczegółach można wstrzymać cały zakład lub przełączyć pojedynczy produkt,
przejść do zapasu produktu i handlu surowcem. Te przejścia pozostawiają decyzje handlowe graczowi.
Suppliers pokazuje lokalnych producentów surowca. Ograniczenie produktu jest widoczne nad listą
jako Product z nazwą i [x] do wyczyszczenia. Surowce naturalne nie mają tego przejścia.
Przy aktywnym wozie czas ETA pochodzi z zaplanowanego terminu dostawy w czasie gry.
Show route pokazuje tę trasę na mapie, a Hide route wyłącza podgląd.

Resources pokazuje ostatni pomiar pól lub drzew. Odliczanie dotyczy dojrzenia przydatnego zasobu,
który dopiero potem może zostać zebrany. Show next growing resource wskazuje go na mapie.
Plant otwiera pasujące narzędzie sadzenia; pola wybiera się i opłaca zwykłym mechanizmem budowy.
Pomiar odświeża się po kroku gospodarki. Sadzonki scenariusza bez uruchomionego cyklu
wzrostu są oznaczone jako nierosnące zgodnie z obecnymi regułami silnika.
Back i Esc wracają kolejno do produktów i listy. Przed pierwszym krokiem symulacji stan pozostaje nieoceniony.

## Uruchamianie

Jeśli masz dostępne polecenie `brew`, zainstaluj zależności:

```sh
brew install cmake ninja sdl3
```

Otwórz **`a1503.command`** z menedżera plików albo uruchom go w terminalu:

```sh
./a1503.command
```

Skrypt buduje grę (gdy nic się nie zmieniło, trwa to sekundę) i uruchamia `bin/a1503.app`
z danymi ze wskazanej instalacji. Jeśli brakuje programów `cmake` i `ninja`, skrypt instaluje
je przez `pip` do `.venv`. Brakującą bibliotekę SDL3 konfiguracja może pobrać i skompilować.

Inne opcje (skrypt przekazuje je do gry):

```sh
./a1503.command --scenario S01_01_01.sze          # od razu przeglądarka scenariuszy (kampania 1)
./a1503.command --island Nord/N_064x064_0001_0B.scp   # od razu przeglądarka wysp
./a1503.command --island --top-down             # wyspy widziane z góry
./a1503.command --island Dschungel/D_128x128_0028_2B.scp --zoom 28 --center 69,61   # zbliżenie
./a1503.command --island --no-relief            # bez wysokości (płasko, jak w 0.2.0)
./a1503.command --island --no-objects           # bez drzew i skał (jak w 0.3.0)
./a1503.command --scenario S01_03_01.sze --zoom 100 --center 133,258 --time 1500   # wiatrak, animacje zatrzymane w 1,5 s
./a1503.command --scenario S01_07_01.sze --city Hypatia --zoom 12   # miasto zaznaczone, z magazynem
./a1503.command --scenario S01_07_01.sze --zoom 40 --center 105,330 --click 395,400   # klik w budynek (punkt okna)
./a1503.command --scenario S01_07_01.sze --zoom 40 --center 118,338 --turn 2   # widok obrócony o 180°
./a1503.command --scenario single39.sze --zoom 24 --center 186,168 --build 2,6 --click 300,470   # menu budowy: mała farma w mieście gracza
./a1503.command --scenario single39.sze --zoom 24 --center 186,168 --build 1,0 --click 380,250 --click 368,256   # droga polna, pole po polu
./a1503.command --scenario single39.sze --zoom 24 --center 201,151 --build 4,3 --click 470,405   # chata rybaka na brzegu
./a1503.command --game                         # gra (jak Singleplayer w menu): pierwszy scenariusz „single…”
./a1503.command --scenario single39.sze --play-seconds 600 --click 400,380   # 10 minut gry od razu, panel miasta
./a1503.command --scenario single39.sze --save gra.a1503save   # zapis do pliku po każdej akcji (i F5)
./a1503.command --load gra.a1503save --zoom 24 --center 186,168 --build -1 --click 212,336   # wczytanie i burzenie
./a1503.command --browse ToolGfx/Startup.tex   # od razu galeria grafik z tym plikiem
./a1503.command --data "/ścieżka/do/instalacji"   # inny folder gry
./a1503.command --screenshot menu.bmp           # jedna klatka do pliku, potem wyjście
./a1503.command --build-only                    # tylko budowanie
./a1503.command --help
```

Gra szuka danych w tej kolejności: `--data`, zmienna środowiskowa `A1503_DATA`, folder wybrany
poprzednim razem, folder programu i foldery nad nim, folder bieżący. W każdym z tych miejsc sprawdza
też podfoldery o typowych nazwach instalacji. Jeśli nic nie znajdzie, pyta o folder.

Klawisze:
- **Menu:** strzałki i Enter albo mysz, Esc kończy.
- **Przeglądarki wysp i scenariuszy:** przeciąganie myszą albo WASD/strzałki przesuwa widok.
  Kursor przy krawędzi widoku przewija mapę. Kółko albo +/− zmienia
  powiększenie, PgUp/PgDn zmienia wyspę lub scenariusz, Tab przełącza widok izometryczny i z
  góry, R włącza i wyłącza rzeźbę terenu, [ i ] zmniejszają i zwiększają wysokości, O włącza
  i wyłącza obiekty (drzewa, skały; tylko w widoku izometrycznym), H włącza i wyłącza cienie drzew,
  U włącza i wyłącza ramę ekranu gry (kliknięcie lub przeciąganie lewym przyciskiem po minimapie przenosi widok, „+”/„−” przy niej
  powiększają mapę świata, lupa „+”/„−” widok, złote strzałki obracają widok), Q i E obracają widok o
  90° w lewo i w prawo, kliknięcie w budynek otwiera jego panel (strzałki
  obracają obrazek, krzyżyk zamyka),
  C otwiera i zamyka menu budowy (zakładki z ikonami gry, lista budynków, kółko nad listą ją
  przewija; pola wybranego budynku idą za myszą, zielone tam, gdzie może stanąć, czerwone z
  powodem, gdzie nie; kliknięcie stawia budynek, T go obraca, prawy klik odkłada wybór, Esc zamyka
  menu). Dla drogi przytrzymaj lewy przycisk i przeciągnij do celu. Puszczenie przycisku buduje
  odcinek, Shift zmienia stronę zakrętu, a Esc lub prawy klik anuluje podgląd. Pola uprawne i las
  można sadzić przez przeciągnięcie prostokąta. Przycisk
  **Demolish (X)** u góry panelu budowy i klawisz X włączają burzenie. Kliknij obiekt, aby go
  usunąć, albo przeciągnij ramkę, aby usunąć drogi i rośliny we własnym mieście. F5 zapisuje grę,
  F9 ją wczytuje, spacja przełącza pauzę,
  a klawisze 1–4 ustawiają szybkość ×1, ×2, ×4 i ×8 (czas i szybkość są na pasku stanu),
  N włącza i wyłącza nazwy miast, B granice miast, a kliknięcie w terytorium miasta otwiera jego
  przegląd, magazyn i handel. Listy towarów przewija się kółkiem lub strzałkami pod listą,
  Home dopasowuje wyspę do okna,
  Esc wraca do menu.
- **Galeria grafik** (pozycja **Graphics gallery** w menu): po lewej lista wszystkich plików `.tex`
  z `ToolGfx` i `Textures`, po prawej miniatury wszystkich tekstur wybranego pliku z numerem
  i rozmiarem. Pisanie filtruje listę plików po nazwie, Backspace usuwa znak. Kliknięcie pliku go
  otwiera, a PgUp/PgDn przechodzą do poprzedniego lub następnego. Kółko przewija listę albo
  miniatury, zależnie od tego, nad czym jest kursor. Strzałki wybierają miniaturę, a kliknięcie
  lub Enter ją powiększa. W powiększeniu Lewo/Prawo zmienia teksturę, PgUp/PgDn przeskakuje o 10,
  Góra/Dół zmienia plik, a Esc lub kliknięcie wraca do miniatur. Esc w miniaturach wraca do menu.
  Miniatury dekodują się stopniowo, po kilka milisekund na klatkę.
- **Wszędzie:** F12 zapisuje zrzut ekranu.

Ustawienia, log (`a1503.log`) i zrzuty ekranu są w `~/Library/Application Support/a1503/`.
Istniejące profile zachowują poprzedni katalog danych.

## Budowanie ręcznie

Wymagane: CMake ≥ 3.25, Ninja, kompilator C++20 i SDL3 (`brew install cmake ninja sdl3`). Jeśli
SDL3 nie ma w systemie, CMake pobiera go i kompiluje razem z projektem.

```sh
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Gra i `a1503-tool` trafiają do `bin/`. Po przeniesieniu katalogu projektu uruchom
`./a1503.command --build-only`. Skrypt zachowuje poprzednią kompilację obok nowej i odtwarza
konfigurację z aktualnymi ścieżkami.

## a1503-tool

```sh
A1503_DATA="/ścieżka/do/instalacji"
bin/a1503-tool save rozgrywka.a1503save
bin/a1503-tool save rozgrywka.a1503save --timeline
bin/a1503-tool save rozgrywka.a1503save --compact > krótszy-zapis.a1503save
bin/a1503-tool graphics "$A1503_DATA/Anlagen.dat" --modes
bin/a1503-tool waterways "$A1503_DATA/Scenes/Islands/Dschungel/D_128x128_0037_2B.scp" --records
bin/a1503-tool island "$A1503_DATA/Scenes/Islands/Dschungel/D_128x128_0037_2B.scp" woda.png 8 --water
bin/a1503-tool ambient "$A1503_DATA/Scenes/Islands/Tundra/T_080x080_0012_1B_Po.scp" --routes
bin/a1503-tool sprite-channel "$A1503_DATA/Anlagen.dat" 501 0 2 0 depth glebia.png --histogram
bin/a1503-tool sprite-overlap "$A1503_DATA/Anlagen.dat" 2 501:0:0 2701:0:0 -16 8 warstwy.png --histogram
bin/a1503-tool sprite-overlap "$A1503_DATA/Anlagen.dat" 2 501:0:0 2701:0:0 -16 8 --signed --pixel -20 -10
bin/a1503-tool sprite-channel "$A1503_DATA/Anlagen.dat" 104 0 2 0 alpha cien.png --shadow
bin/a1503-tool figure-channel "$A1503_DATA/Figuren.dat" 1502 4 2 0 alpha statek-krycie.png --crop
bin/a1503-tool deposits "$A1503_DATA/Scenes/Islands"
bin/a1503-tool deposits "$A1503_DATA/Scenes/Islands/Tundra" --details
bin/a1503-tool deposits "$A1503_DATA/Scenes/Islands/Tundra" --sites
bin/a1503-tool island "$A1503_DATA/Scenes/Islands/Tundra/T_080x080_0012_1B_Po.scp" zloza.png 12 --mining
bin/a1503-tool chunks "$A1503_DATA/Figuren.dat" 3        # drzewo chunków
bin/a1503-tool textures "$A1503_DATA/ToolGfx/Startup.tex" # palety i tekstury
bin/a1503-tool export "$A1503_DATA/ToolGfx/Startup.tex" 2 menu.png
bin/a1503-tool text "$A1503_DATA/Languages/Texte.dat" STARTUP:SPLASH
bin/a1503-tool prices "$A1503_DATA/Data/BGruppen.dat"    # ceny bazowe, premie klimatyczne i PreisLevel
bin/a1503-tool island "$A1503_DATA/Scenes/Islands/Nord/N_064x064_0001_0B.scp" wyspa.png 32
bin/a1503-tool anlage "$A1503_DATA/Anlagen.dat" 501 pionierhaus.png 0   # obiekt i jego sprite'y
bin/a1503-tool scenario "$A1503_DATA/Languages/Eng/Scenes/0100Kampagne01/S01_07_01.sze"   # świat, jednostki, miasta i ich załogi
bin/a1503-tool scenario-diff przed.sze po.sze
bin/a1503-tool scenario-diff przed.sze po.sze --city 0 13
bin/a1503-tool figure "$A1503_DATA/Figuren.dat" 1502 statek.png 0   # postać i jej animacja
bin/a1503-tool font "$A1503_DATA/ToolGfx/MainMedium.zei" napis.png "Größe 1503"   # czcionka i napis nią
```

## Formaty plików (rozpoznane do tej pory)

Pliki binarne (`.tex`, `.inc`, `Figuren*.dat`, `Anlagen*.dat`) to drzewo chunków. Każdy chunk ma
nagłówek: 12 bajtów nazwy (ASCII zakończone zerem; w starszych plikach po zerze są śmieci) i
4 bajty długości (little-endian). Cały plik to chunk `ANNO`.

| Chunk | Zawartość |
|---|---|
| `COLOR` | `u32 0, u32 id`, potem `BODY` z 256 kolorami po 4 bajty: **B, G, R**, 0 |
| `TEXTURE` | `u32 0, u32 id`, potem `HEAD` (36 B) i `BODY` |
| `HEAD` | `u16 szer, u16 wys, u16 id palety, u16 bity (8), u16 ?, char[10] format, u32 ?, i16 hotX?, i16 hotY?`. Znaczenie pól ze znakiem zapytania jest tylko przypuszczeniem: `u32` to zwykle `0x00FF00FF` (kolor-klucz?), dwa `i16` wyglądają na punkt zaczepienia |
| `ACCESS` (`.inc`) | wpisy `"nazwa,id"` zakończone zerem, które nazywają tekstury |

Formaty pikseli:
- `TEX_RGB`: `szer × wys` indeksów palety, bez przezroczystości (tekstury terenu w `Textures/`).
- `BSH_RGB`: RLE. Bajt `s`: `0xFF` to koniec obrazu, `0xFE` to koniec wiersza, w innym wypadku
  pomija się `s` przezroczystych pikseli, czyta bajt `n` i kopiuje `n` indeksów.

`Texte.dat` (CP1252, CRLF) dzieli się na sekcje `[NAZWA]` z wierszami `id:tekst` albo wierszami
w ustalonej kolejności. `Languages/Texte.dat` zawiera język instalacji.

### Ekran gry (`ToolGfx/Fenster.tex`)

`Fenster.tex` ma grafiki interfejsu gry, a `Fenster.inc` ich nazwy (opis źródeł jest w
`Data/Fenster.dat`). Gdzie co stoi na ekranie, pliki nie mówią: układ a1503 wynika z rozmiarów
grafik, które pasują do ekranu 1024×768.

| Nazwa | Rozmiar | Co to jest |
|---|---|---|
| `STATUSBAR` | 780×43 | pasek stanu u góry (780 = 1024 − 245) |
| `BOTTOM_BAR_TILEABLE`, `BOTTOM_BAR_END` | 895×35, 2×35 | dolny pasek |
| `SIDE_BAR_TILEABLE`, `SIDE_BAR_TOP` | 245×681, 245×6 | tło paska bocznego |
| `WELTKARTE` | 245×248 | pergamin z przezroczystym rombem na mapę świata (wierzchołki 117/11, 244/75, 117/138, 0/75; proporcje 2:1 jak rzut izometryczny), przyciski zoomu i obrotu |
| `MAINUNTERGRUND`, `MAX_PIC`, `MAX_PIC2` | 245×524 | kamienny panel pod mapą (`MAX_PIC` ma zdjęcie zespołu twórców) |
| `WARENICONS_ROHSTOFF`, `_BEDARF`, `_BAUMATERIAL`, `_WAFFEN` | 50×50 | ikony towarów: nazwana tekstura i kolejne, tyle ile `Texte.dat` ma nazw towarów w grupie (21, 14, 4, 8; za nimi zaczyna się następna nazwana grupa, np. `_GREY`) |
| `INFOUNTERGRUND` | 220×466 | panel budynku: pole nazwy (16/13, 188×22), okno obrazka (42/53, 136×146) ze strzałkami obrotu, pola kosztów z ikonami narzędzi, drewna, cegieł, marmuru (16/260, 120/260, 16/290, 120/290; po 84×22) i złota (16/320, 188×22), pole utrzymania (16/380), krzyżyk (≈184/428) |
| `STADT_BILANZ_BK`, `VKEK_HINTERGRUND`, `WOHNHAUS_PLATTE`, … | ok. 245×468 | panele bilansu miasta, handlu i domu (jeszcze nie używane) |

- **Dolny pasek** ma 35 jednostek wysokości. `statusbaraddon.tex` dostarcza grafiki skarbca, materiałów,
  ludności, pomocy, upraw oraz alertów. Po wybraniu budynku pasek pokazuje koszt na niebiesko,
  a brakujące zasoby migają na czerwono. Własne miasto pod kursorem ma pierwszeństwo przed zaznaczonym.
  Ikony upraw znad oglądanej wyspy pozostają widoczne po przejściu kursorem na pasek. Wyspę można
  rozpoznać również z wybranego własnego statku w przyjętym zasięgu 12 pól. Nowe odkrycia
  własnych statków są odtwarzane z dziennika rozgrywki. Zapisane flagi `DISCOVER` pozwalają
  ponownie odczytać uprawy odkrytej wyspy pod kursorem. Pomoc pod `?` udostępnia
  zegar i sterowanie tempem w szerokich oknach. Tempo jest również w opcjach i pod klawiszami 1–4.
- **Rama** używa `SIDE_BAR_TILEABLE`, `BOTTOM_BAR_TILEABLE` oraz `FUELLER03` z łańcuchem
  pod właściwą zawartością wysokiego panelu. Panel w natywnej skali ma 245 jednostek szerokości.
  Cztery karty to `MAINTAB`, nagłówek to `PLANKEGROSS`, panel budowy używa ilustrowanego tła
  `VIEWINFOPIONIERMAIN_BK`, a lista zapisów `OPTION_BK_SAVELIST` z przyciskami `OPTION_SCROLLER`.
  Kategoria ozdób korzysta z 21 pozycji `THUMBNAILZIERDE`, w tym jednej pustej.
- **Minimapa** ma pergamin `KARTE_NORDUNG` i ramę `WELTKARTE`. Woda odsłania fakturę
  pergaminu, ląd ma kolory terenu i właścicieli terytoriów. Lewa część wychodzi poza panel i przyjmuje
  kliknięcie oraz przeciąganie. Biały obrys wskazuje bieżący widok. Przyciski ramy obsługują przybliżanie
  minimapy, przybliżanie świata i obrót świata.

### Dźwięk i komunikaty

Pomoc z instalacji, w pliku `help/Sprachmeldungen.htm`, opisuje możliwość wyciszania kategorii
komunikatów. Kolejność komunikatów zawiera sekcja `TOOLTIP:STATUSBAR` w `Texte.dat`. Dla podanych
pozycji tabela zdarzeń w bazowym i rozszerzonym module interfejsu wskazuje te same numery początkowe
i liczby wariantów. Wszystkie pliki z tabeli występują w sprawdzonej wersji językowej.

| Zdarzenie | Indeks tekstu od zera | Numery WAV |
|---|---:|---:|
| Wyczerpanie rudy | 25 | 1145–1151 |
| Zaraza | 27 | 1164–1171 |
| Pożar | 28 | 1172–1177 |
| Ukończenie badań | 247 | 1940–1946 |

a1503 wybiera bank `Languages/<język>/Speech` na podstawie sekcji `SPEECHGROUP`. Przy braku
dopasowania używa głównego `Speech` albo jedynego zainstalowanego banku językowego. Muzyka i mowa
korzystają z dwóch strumieni SDL z osobnymi suwakami głośności. Pomoc `Musik.htm` potwierdza,
że zaznaczenie utworu dodaje go do playlisty, a `Sprachmeldungen.htm` opisuje wyciszanie całych
kategorii. Kolejność jedenastu wierszy pochodzi z `SPEECHGROUP`. Pożar i zaraza są przypięte do
`Catastrophe`, wyczerpanie rudy w a1503 do `Needs`, a ukończenie badań do `Reward buildings`.
Pozostałe kategorie czekają na obsługę zdarzeń i identyfikację próbek. Pomoc
`Spielstand_laden.htm` i `Spielstand_speichern.htm` określa role listy, pola nazwy i ikon.
Muzyka pokazuje zapętlany katalog `Music/normal`. Utwory z `Music/discover` pełnią rolę wstępu.

### Ceny i mieszkańcy (`Data/BGruppen.dat`)

Plik tekstowy (CP1252, komentarze po `;`):
- `[WAREN]` zawiera 48 cen bazowych `Preis` i premie `Bonus` przypisane do klimatów. Jedenaście
  towarów ma dodatkowo po trzy liczby `PreisLevel`. Dla soli to `0,5,8`, dla biżuterii `0,10,15`.
  Narzędzie `a1503-tool prices` pokazuje wszystkie odczytane wartości.
- `[BGRUPPE]`: pięć klas mieszkańców (`BGruppeNr: PIONIER`, `SIEDLER`, `BUERGER`, `KAUFLEUTE`,
  `ARISTOKRATEN`, te same nazwy co rodzaje domów w `PRODTYPE`), `Wohnmax` (ilu mieszkańców mieści
  dom: 8, 15, 28, 42, 30), tabele nastroju `NahrungTab`, `BedarfTab`, `InfraTab` (po 21 wartości od
  −2 do 2), `VermehrTab` (5 liczb) i potrzeby: `Ware` (towar albo budynek: `WIRTSHAUS`, `KAPELLE`,
  `SCHULE`, `KIRCHE`, `BADEHAUS`, `HOCHSCHULE`, `THEATER`, `PARK`), `Menge`, `Priority` (`HIGH`,
  `NORMAL`, `LOW`) i `Force` (`TRUE`: potrzebne; `FALSE`: tylko do awansu, w komentarzach pliku
  „Aufstieg !!”);
- `[BAUSTUFEN]`: poziomy, na których klasa odblokowuje budynki (jeszcze nie odczytane).

### Czcionki (`*.zei`)

31 plików w `ToolGfx/`, `Textures/` i `Languages/<język>/`: czcionki bitmapowe z obrysem i cieniem,
po jednym znaku na kod CP1252 (są więc ä, ö, ü, ß, é, €, –).

| Chunk | Zawartość |
|---|---|
| `CHARSET` | cały plik |
| `HEAD` | 2064 B: `u16 a, u16 b` (22 i 24 w `Startup.zei`, 11 i 17 w `MainSmall.zei`; znaczenie niejasne, żadna nie jest dokładnie linią bazową), 12 B zer, potem 256 rekordów po 8 B: `u32 przesunięcie do następnego znaku, u32 rozmiar danych` (0: brak znaku; kody 0–31 nie mają znaków, 32–255 mają wszystkie) |
| `BODY` | dane znaków po kolei, w RLE jak sprite'y: bajt `s`, `0xFF` koniec, `0xFE` następny wiersz, inaczej pomiń `s` pikseli, czytaj licznik `n` i `n` bajtów pikseli |

- **Piksel** to 1 (litera), 2 (ciemny obrys) albo 3 (cień w prawo w dół). Kolor nadaje gra: a1503
  maluje literę kolorem tekstu, obrys na czarno, a cień czernią o kryciu 43%.
- **Wysokość:** każdy znak czcionki ma tyle samo wierszy (13–37).
- **Szerokość:** piksele są tak szerokie jak przesunięcie, ale w `MainSmall8` i `MainMedium8` o jedną
  kolumnę szersze (wszystkie 223 znaki z pikselami), czyli wchodzą na następny znak.
- **Linię bazową** i górę wielkich liter a1503 wylicza z liter „x” i „H”.
- **Rozmiary.** a1503 rysuje tekst czcionkami `MainSmall`, `MainMedium` i `MainLarge` z
  `ToolGfx/` (wielkie litery wysokie na 10, 14 i 20 px). Bierze tę, która najbliżej pasuje do
  potrzebnej wielkości, i rysuje ją 1:1, jeśli różnica jest mała. Bez tych plików wraca do czcionki
  SDL, która ma tylko ASCII. W `Languages/Eng/` `MainSmall` i `MainMedium` są identyczne (25
  wierszy), więc a1503 używa wersji z `ToolGfx/`.

### Wyspy (`Scenes/Islands/<klimat>/*.scp`)

Raport `a1503-tool island` pokazuje surową wartość Z i flagi nagłówka przy `WHALE`, a przy każdym
przesunięciu także odwołanie i pole wstępne. Wśród 464 lokalnych plików wysp odczytano 367
rekordów `WHALE`. W 326 z nich trzy odwołania mają kolejne wartości. Na poziomie pojedynczej wyspy
znaleziono jeden powtórzony niezerowy identyfikator. Przeznaczenie odwołań pozostaje otwarte.

Dla wystąpień górniczych na wyspach ze stanowiskami raport wypisuje najbliższe stanowisko
i odległość w polach. Wśród 1652 takich wystąpień 1314 wypada w odległości do około czterech pól.
To pomiar odległości geometrycznej. Powiązanie konkretnego złoża ze stanowiskiem wymaga dalszego sprawdzenia.


`ANNO` zawiera `WARETYPE` (nazwy towarów) i `INSEL5`: `u32 0, u16 szer, u16 wys, u32 0`, a w środku
chunki wyspy. Po chunkach niektóre pliki mają jeszcze bajty, które nie są chunkami. W 21 pustych
szablonach `*_DUMMY.scp` występuje starszy `INSEL4` (8 bajtów: `u16 szer, u16 wys, u32 0`); jego
chunki leżą wtedy obok, a nie w środku. Rozmiary wysp: 64, 80, 128 i 256 pól.

| Chunk | Zawartość | Pewność |
|---|---|---|
| `GFXID` | blok: `u16 x, u16 y, u8 szer, u8 wys`, potem `szer×wys` wartości `u16` (grafika pola, niżej) | sprawdzone |
| `HEIGHT` | blok jak wyżej, wartości `u8`: wysokość terenu (niżej) | struktura i znaczenie sprawdzone, położenie próbki i skala to przypuszczenie |
| `INFO` | 12 B; bajt 0 to klimat: 0 Polar, 1 Tundra, 2 Nord, 3 Praerie, 4 Dschungel, 5 Steppe (zgadza się z folderem we wszystkich plikach); pozostałe bajty nieznane | bajt 0 sprawdzony |
| `GELAENDE` | blok jak wyżej, potem rekordy po 6 B: `u16` obiekt (bity 0–13 id w `Anlagen.dat`, bity 14–15 obrót), `u8` licznik wzrostu (0–19), `u8` wysokość, `u8 x`, `u8 y` w bloku | sprawdzone (niżej) |
| `PROD2` | te same bloki i rekordy co `GELAENDE`, ale dla tego, co zbudowali ludzie: drogi, mury, pomosty, place, domy, farmy (w scenariuszach; w plikach wysp puste) | sprawdzone (niżej) |
| `HIRSCH` | 13 919 rekordów po 8 B w 9 scenariuszach: `u16 x, u16 y` (nieparzyste współrzędne lokalne, interpretowane jako środki kwadratów 2×2), `u16 0`, `u16` 0, 137, 138 albo 255 | układ sprawdzony, znaczenie ostatniego pola pozostaje otwarte |
| `BERGWERK2` | rekordy `ENTRY` po 4 B: 12 bitów x, 12 bitów y i 1 B obrotu | potencjalne miejsca górnicze |
| `OCCUR` | typ 389: 42 B z pozycją `float x, y, z` i podrekordem `WHALE` (18 B). Trzy wpisy po 6 B: `u16` pole wstępne, `i8 dx, i8 dy, u16` odwołanie | 988 pozycji na wodzie. Wszystkie 2705 przesuniętych punktów, które leżą w granicach wyspy, też wypadają w wodzie |
| `OCCUR` | rekordy `ENTRY2`, typ 390: `u16` znaczniki nagłówka, `u16` typ, `float x, y, z`, dwa surowe `u32` | znaczenie ostatnich dwóch liczb pozostaje do ustalenia |
| `FRUCHTBAR` | `szerokość × wysokość` bajtów od 0 do 10, wierszami | a1503 używa ich jako bazowej żyzności 0–100% w krokach 10 p.p. |
| `FLUESSE` | blok pozycji i obrotów w tym samym formacie co `GELAENDE` | ID 2701–2707 to elementy rzek, 2708 to przybój |
| `ANBAU` | lista identyfikatorów upraw w CP1252 rozdzielonych zerami | pełna przydatność na wyspie, jeśli pozwala klimat |
| `DISCOVER` | `u32`, dolne 16 bitów to flagi odkrycia według numeru gracza | górne 16 bitów zachowujemy w surowej wartości |
| `KONTORID` | surowe `u16` | w porównaniu ze scenariuszami może oznaczać kolejny numer magazynu |

Bloki mają 32×32 pola (16 na brzegu wysp 80×80) i razem pokrywają całą wyspę.

**Uprawy specjalne.** W pomocy z instalacji strony pól opisują dopuszczalne klimaty, a
`Fruchtbarkeit.htm` opisuje odczyt 50% i 100% na dolnym pasku. Obliczenie w module świata odczytuje
maskę klimatu rośliny i dzieli żyzność przez dwa, gdy dana uprawa nie występuje w `ANBAU`. Pasek pokazuje
więc 100% dla uprawy z wpisem i 50% dla pozostałej uprawy zgodnej z klimatem. Regiony polarne i tundra
nie pokazują upraw specjalnych. Powszechne uprawy takie jak zboże, len i ziemniaki pozostają poza tym
wskaźnikiem. Diagnostyka z `--records` rozróżnia surowy zapis i wynik dla danego klimatu.
Od wersji 23 produkcja korzysta z tego samego mnożnika po zastosowaniu bonusu studni do gleby.
Brak metadanych zachowuje produkcję wynikającą z gleby. Dzienniki wersji 1–22 pomijają nowy mnożnik.

W 1112 blokach `FRUCHTBAR` z plików wysp i scenariuszy rozmiar zgadzał się z liczbą pól, a bajty
mieściły się w zakresie 0–10. Dla istniejących rekordów upraw (ID 700–759) odczyt wierszami dał
24 947 trafień w wartość 10, a odczyt kolumnami 18 746. a1503 stosuje układ wierszowy.
Brak poprawnego bloku daje bazową żyzność 100%.

a1503 używa znaczników `HIRSCH` we wszystkich sześciu klimatach. Na każde 16×16 pól przypada
najwyżej jedno zwierzę. W zależności od klimatu wybrana jest figura lisa polarnego (`516`),
białego zająca (`514`), jelenia (`501`), brązowego zająca (`502`), goryla (`531`)
lub wielbłąda (`507`). Zwierzę chodzi po wolnych polach lądu o zbliżonej wysokości i zatrzymuje
się na końcach. Wybór figur według klimatu jest regułą a1503.

Wieloryb (`1202`) pływa kolejno do osiągalnych punktów danego rekordu `WHALE` i wraca do jego
pozycji głównej między rejsami. Każda trasa biegnie po wodzie w granicach wyspy i omija zabudowę.
Gdy zapisane przesunięcia nie prowadzą do osiągalnego celu, a1503 wybiera cel w pobliżu początku,
jeśli istnieje przejście. W wyborze celu bierze udział przesunięcie, a interpretacja odwołania
pozostaje otwarta. We wszystkich 464 plikach wysp i 50 scenariuszach angielskich odwołanie 65535
wystąpiło 1656 razy i zawsze towarzyszyło zerowemu przesunięciu.

Klawisz V pokazuje trasy z bliska. Złoty kolor oznacza pieszych, zielony zwierzęta lądowe,
a niebieski wieloryby. Bledsze linie pokazują trasy alternatywne. Shift+V zmienia filtr.
`a1503-tool ambient --routes` zestawia na każdej wyspie aktorów i odcinki tras z rekordami
`HIRSCH` oraz `WHALE`. Raport scenariusza obejmuje wyspy wbudowane.

**Rzeki, płycizny i przybój.** Pozycje i wysokości z `FLUESSE` wskazują koryto, a mapa wysokości
wyznacza połączenia między jego odcinkami. Trasowanie zaczyna się na płyciznach, wybiera niższe
dno i ogranicza przekraczanie progów terenu. Ujścia oznaczone w zamkniętych zagłębieniach mogą
prowadzić do zbiornika. Poziom powierzchni wody na trasie nie rośnie w dół rzeki. Poniżej
wysokości 12 rzeka przechodzi w tę samą półprzezroczystą warstwę co sąsiednia płycizna.

Przy kilku ujściach silnik rozdziela dopływ zgodnie z zachowaniem przepływu na rozwidleniu.
Ujścia połączone z morzem mają wspólny poziom odniesienia. Dopływ jest szacowany na podstawie
odgałęzienia biegnącego w głąb lądu, poza korytem łączącym ujścia. W pobliżu zapisanego znacznika
płytsze ujście może łączyć się z morzem przy wysokości dna 12. Model opisuje stały kierunek nurtu.
[Podręcznik HEC-RAS, warunki w węzłach sieci rzecznych](https://www.hec.usace.army.mil/software/hec-ras/documentation/HEC-RAS_6.0_Reference_Manual.pdf#page=67)

Test regresji obejmuje krótką i długą odnogę, płytkie ujście i lokalne wzniesienie dna na odnodze.
W `N_256x256_0006_2B` sprawdzono dopływ z gór i kierunek obu odpływów, także w siedmiu
scenariuszach zawierających tę wyspę. Przesunięcie tekstury sprawdzono dla czterech obrotów kamery.

Tekstura wody porusza się zgodnie z kierunkiem przepływu. Dwa przesunięte cykle wygładzają
powtórzenia wzoru. Wodospady `2702`, bystrza `2705–2707` i przybój określają miejsce i natężenie
piany, rysowanej tylko na wyciętej powierzchni wody przed obiektami. Falujące krycie wielorybów
pozwala widzieć teksturę morza przez ich sylwetki. W buforowanym dalekim widoku animacje na wyspach
są zatrzymane. Y przełącza efekty wody, a Shift+Y pokazuje identyfikator, współrzędne, obrót
i wysokość znaczników zapisanych w mapie.

Sprawdzono klatki przed i po zmianie na `N_128x128_0019_2B`, `N_128x128_0017_3B`
oraz `D_128x128_0037_2B`. Pomiar tekstury na czterech obrotach kamery potwierdził ruch w
kierunku odpływu. W 464 plikach wysp znaleziono 72 wyspy z rzekami. Przy 231 z 232 znaczników
ujścia był połączony odcinek wody. Samotny znacznik `2703` na `N_128x128_0002_3B` przy
`19,27` nie ma innego wpisu rzeki w promieniu 10 pól.

W 464 plikach wysp odczytano 7556 elementów rzek i 13 339 elementów przyboju. W 668
wbudowanych wyspach 50 angielskich scenariuszy odczytano 9309 elementów rzek i 2902
elementy przyboju. Wszystkie odwołania w tych plikach miały znany obiekt graficzny.
`ANBAU` występuje w całej tej próbie. W 220 z 225 scenariuszowych
wysp zawierających oba źródła numeracji `KONTORID` równa się największemu numerowi
`KONTID` budynku powiększonemu o jeden. Pięć wyjątków wymaga dalszego sprawdzenia.

**Grafika pola (`GFXID`)** wskazuje fragment tekstury z `Textures/Felder.tex`:
- **bity 8–15:** id tekstury (11–157). Wartość 0 to otwarte morze: jego komórki mają ten sam
  schemat 3×3 co ląd. Daleko od brzegu cały `GFXID` wynosi 0, więc komórka jest wyliczana z pozycji
  pola. Tekstura 32 „Meer01” dla morza to na razie zastępstwo, dopóki nie wiadomo, czym oryginał
  rysuje morze. Komórkę liczymy z pozycji w świecie (`(x wyspy + x) % 3`), a otwarte morze poza
  prostokątami wysp ma tę samą teksturę w blokach 3×3 pól, więc woda wyspy przechodzi w nie bez
  widocznej krawędzi. Z daleka (zoom poniżej 6) otwarte morze ma średni kolor tekstury. Wyspy z
  komórkami morza zapisanymi w `GFXID` układają je od `(x + 1) % 3`, a pola z `GFXID` 0 od `x % 3`.
  To przesunięcie nie jest jeszcze wyjaśnione;
- **bity 2–7:** numer komórki `n`, gdzie kolumna to `n / 8`, a wiersz `n % 8`, oba w zakresie 0–5.
  Każda tekstura 256×256 to siatka 6×6 komórek (`Data/Wachstum.dat`: `Size: 6, 6`) złożona z 2×2
  ćwiartek po 3×3 komórki. Komórka ma 256/6 ≈ 42,7 teksela;
- **bity 0–1:** obrót. Sąsiednie pola idą przez teksturę tak (policzone na 6,2 mln pól wszystkich wysp):
  - r0: w prawo kolumna +1, w dół wiersz +1;
  - r1: w prawo wiersz +1, w dół kolumna −1;
  - r2: w prawo kolumna −1, w dół wiersz −1;
  - r3: w prawo wiersz −1, w dół kolumna +1.

  Komórka jest obrócona tak samo, więc sąsiednie pola łączą się bez szwu.

Sprawdzone są siatka 6×6 i obroty: statystyka jest w testach, a obrazy łączą się bez szwów. Tylko
przypuszczeniem jest to, że „kolumna” to oś x tekstury, a nie y, bo transponowana siatka wyglądałaby
tak samo. 54 z 6,2 mln pól wychodzi poza siatkę 6×6, a 9 pól wskazuje nieistniejącą teksturę 205;
takie pola nie są rysowane.

**Wysokości (`HEIGHT`).** Każde pole ma jedną wartość: morze 0, płycizna 0–24, plaża 16–48, zwykły
ląd 48, skały i góry 64–208. Sąsiednie pola różnią się zwykle o 0, 4, 8 albo 16, więc to płynna mapa
wysokości.
- **Położenie próbki (przypuszczenie):** a1503 traktuje wartość pola jako wysokość jego lewego
  górnego narożnika. Sprawdziłem cztery możliwe ułożenia na wszystkich wyspach. To ułożenie daje
  najwięcej płaskich łąk (97,5%) i najwięcej pochyłych skał (70,8%), ale przewaga nad pozostałymi
  wynosi tylko 1–2 punkty procentowe.
- **Skala (nasz wybór):** wysokość 64 podnosi punkt o połowę szerokości pola w rzucie izometrycznym.
  Można ją zmieniać klawiszami [ i ].
- **Cieniowanie (nasz wybór, nie oryginału):** światło pada z północnego zachodu.

**Obiekty (`GELAENDE`).** Wszystkie ok. 2 mln rekordów z wysp wskazują istniejące obiekty
`Anlagen.dat`.
- **Wysokość:** bajt wysokości w 90% równa się `HEIGHT` w tym polu.
- **Kolejność osi:** dla obiektów poza zwykłym poziomem lądu wysokość pasuje do pola w 53% przy
  (x, y), a tylko w 18% przy zamienionych osiach.
- **Punkt zaczepienia:** obiekt stoi w środku swoich pól. Dla obiektów większych niż 1×1 to
  przypuszczenie.

**Przegląd górniczy.** Wciśnij M w podglądzie wyspy, scenariusza lub podczas gry i przybliż mapę.
Złote kwadraty pokazują miejsca i zapisany obrót, a turkusowe romby wskazują wystąpienia typu 390.
Najedź kursorem na znacznik, aby zobaczyć jego współrzędne lokalne. `a1503-tool island` wypisuje
rekordy wraz z surowymi polami, a `a1503-tool scenario` podaje ich liczbę dla każdej wbudowanej wyspy.
W 464 plikach wysp i 55 scenariuszach odczytano 15 529 miejsc i 3372 wystąpienia. We wszystkich
118 przypadkach, w których kotwica istniejącego obiektu górniczego (ID 1200–1220) pokrywała się
ze znacznikiem miejsca, zgadzał się też obrót. Stan odkrycia, rodzaj pokładu i zasobność wymagają
dalszego potwierdzenia.

### Obiekty (`Anlagen.dat`)

| Chunk | Zawartość |
|---|---|
| `COLORS` | wpisy `ENTRY`: `u32 0, u32 id palety`, potem mini-chunki (6 B nazwy, `u16` długość): `BODY` (256 kolorów **B, G, R**, 0) i `NAME` (np. `Farbtabellen\Laubbaum01.pcx`); 423 palety |
| `ANLAGEN` | 909 wpisów `ENTRY` (`u32 0, u32 id`): `HEAD` (bajty 0, 1 to rozmiar w polach; bajty 3, 4, 5, 6 to materiały budowy: cegły, drewno, narzędzia, marmur; `u16` pod 8 to złoto, niżej), `COLORS` (lista id palet, często z zerami, np. `[0, 0, 9]`; którą bierze sprite, mówi jego rekord), `WARE` (np. `BAUM`), `PRODTYPE` (rodzaj, niżej), `HAEUSER` |
| `PRODTYPE` | czym jest obiekt (70 rodzajów): `PIONIER`, `SIEDLER`, `BUERGER`, `KAUFLEUTE`, `ARISTOKRATEN` (domy pięciu klas mieszkańców), `HANDWERK`, `PLANTAGE`, `MARKT`, `KONTOR`, `WACHTURM`, `STRASSE`, `ROHSTOFF` (rośliny), … |
| `HAEUSER` | zestawy grafik `ENTRY`, rysowane wszystkie (niżej): `u16 numer, u16 typ, float ×3` (przesunięcie), potem `TITLE` (np. `GrosseFichte02`), `ANIM`, `SHADOW` i `TEXTURES` dla zoomów 0, 1, 2: `u32 zoom, u32 liczba`, potem rekordy po 36 B: `u16 szer, u16 wys, u16 paleta (pozycja na liście COLORS), u16 bity, char[12] format, i16 hotX, i16 hotY, u32 przesunięcie, u32 rozmiar, u32 ?` |
| `ANIM` | `u16 0, u16 klatki, u16 ms na klatkę, u16 tryb` (surowe 0, 256 albo 512), 16 B zer |
| `SHADOW` | `u32 3, u32 0`, potem chunki zestawu (`ANIM`, `TEXTURES`, `TITLE`) ze sprite'ami `BSH_ALPHA`: cień każdego sprite'a zestawu |

Raport `a1503-tool graphics --modes` zestawia surowe tryby i reguły odtwarzania.
W podstawowym pliku znaleziono 3 zestawy z wartością 256 (młyn i dwa warianty głębokiej
kopalni) oraz 37 zestawów z 512 (33 nakładki produkcyjne i 4 drugie flagi wież).

W rozgrywce a1503 tryb 256 rusza podczas pracy i wraca do pierwszej klatki w przestoju.
Nakładki produkcyjne trybu 512 znikają podczas przestoju, a druga flaga wieży z tego trybu
wymaga wpisu załogi ze scenariusza. Animacja korzysta z czasu gry, a dalekie widoki buforują
statyczne obiekty. To interpretacja użyta w a1503. W przeglądarce map G zatrzymuje czas podglądu,
a Shift+G przesuwa go o 50 ms. Zmiany klatek najlepiej widać z bliska w widoku izometrycznym.

`sprite-channel` wypisuje lub eksportuje kanał budynku, a `figure-channel` kanał wybranej akcji
postaci lub statku. Mapa `depth` zachowuje maskę krycia, w tym widoczne piksele z głębią 0.
Mapa `alpha` pokazuje brak pokrycia jako czerń i pełne krycie jako biel. Można wybrać cień
budynku przez `--shadow`. `--histogram` liczy wartości z danych, `--crop` usuwa pusty margines
i podaje przesunięcie punktu zaczepienia, a `--normalize` rozciąga zakres głębi w PNG.
Znaczenie absolutnych wartości głębi przy porównywaniu dwóch sprite’ów pozostaje otwarte.

`sprite-overlap` pozwala porównać dwie warstwy na tej samej płaszczyźnie. Zapis
`ID:SET:INDEX` wybiera obiekt, zestaw i indeks sprite’a dla wspólnego zbliżenia.
Pozycja drugiego punktu zaczepienia oraz sonda piksela są podawane w pikselach względem
pierwszego punktu. `--bias` dodaje korektę do głębi drugiego sprite’a. `--signed` traktuje
surowe wartości od 128 wzwyż jako ujemne. Przy remisie i braku kanału Z obowiązuje kolejność
malarska z drugim sprite’em na wierzchu.

W PNG u góry są kolejność malarska i wariant z niższą głębią z przodu, a na dole wariant z wyższą
głębią z przodu i mapa klas. Raport podaje legendę. Dla pary domu 501 i rzeki 2701 przy przesunięciu
(-16, 8) wystąpiły 183 wspólne piksele. Bez znaku w 156 z nich niższą wartość miał dom, a w 27
rzeka. Ze znakiem dom miał niższą wartość we wszystkich 183. Nakładka dymu 1004 miała 204
wspólne piksele z domem w osobnej próbie, z czego 147 częściowo przezroczystych. Dym ma
format bez Z. Wyniki pozwalają sprawdzać hipotezy dotyczące Z. Reguła stosowana przez
oryginalny renderer pozostaje otwarta.
| `ENTRANCE` | pary `float x, y` od narożnika obrysu dla obrotu zerowego |
| `WALKMASK` | wiersze `u32` z bitami zajętych podpol. Każde pole dzieli się na 3×3 podpola |
| `FIREPOS` | trójki `float dx, wysokość, dy`. Pozycje poziome są względem środka budynku |
| `BODY2`, `GFXDATA`, `SOUND2` | jeszcze nie używane (`GFXDATA` zaczyna się nazwą pliku `.tga` grafika) |
| `TEXTURES` (3×) | piksele sprite'ów zoomu 0, 1, 2 (147, 39 i 10 MB): `u32 zoom, u32 liczba`, potem dane; przesunięcie z rekordu liczy się od końca tych 8 bajtów |

W `Anlagen.dat` wejścia mają 314 typy obiektów, a punkty ognia 26.
W 5614 z 5945 miejsc scenariuszy z rozpoznanymi dojściami i przyległą drogą co najmniej jedno
dojście wychodzi na drogę dla obrotu zapisanego w scenariuszu. Przy przeciwnym znaku obrotów
pasuje 5281 miejsc. Dojścia a1503 wyznacza przez przejście od punktów `ENTRANCE` po wolnych
podpolach `WALKMASK` aż do krawędzi obrysu. Gdy punkt wypada w ścianie, sprawdza sąsiednie
podpola. Brak rozpoznanego dojścia pozostawia dostęp przez zwykły obwód.

**Piksele sprite'ów (`BSH_RGB` + przyrostek)** są kodowane wierszami (RLE). Bajt `s`: `0xFF` to
koniec, `0xFE` to następny wiersz, a w innym wypadku pomija się `s` przezroczystych pikseli i czyta
licznik `n`.
- **Przyrostek zaczynający się od `A`:** licznik ma długość w bitach 0–5, a krycie w bitach 6–7
  (0–3, rysowane jako (v+1)/4; to przypuszczenie).
- **`Z` w przyrostku (`Z`, `AZ`, `WZ`, `ZM`):** piksel ma 2 bajty, głębokość i indeks koloru.
- **Pozostałe (`V`, `AV`, `H`, `AH`):** piksel to 1 bajt.
- **`BSH_ALPHA` (cienie):** te same pary „pomiń, licznik”, ale bez bajtów pikseli: `n` pikseli to
  cień. Wiersz sumuje się do szerokości albo kończy wcześniej, nigdy nie jest dłuższy (sprawdzone na
  wszystkich 2998 wierszach zoomu 2). Jak ciemny jest cień, plik nie mówi: a1503 rysuje czerń
  o kryciu 45% (nasz wybór).
- **Wyjątki:** 17 obiektów ma sprite'y bez znacznika końca albo z wierszem dłuższym o 1–3 piksele.
  Są przycinane.

**Koszty budowy (`HEAD`).** `u16` pod bajtem 8 to złoto: 12 000 za katedrę, 2500 za teatr, 300 za
młyn, 10 za drogę brukowaną. Bajt 6 mają tylko budowle arystokratów (katedra 30, teatr 20, łaźnia
10, domy arystokratów 5), czyli to marmur. Bajty 3, 4, 5 to pozostałe materiały: domy pionierów mają
tylko bajt 4 (3, drewno), drogi brukowane i kamienne mury tylko bajt 3 (1, cegły), więc bajt 5 to
narzędzia. Kolejność cegły / drewno / narzędzia jest przypuszczeniem. Bajt 2 jest nieznany.

**Wybór sprite'a.** Dla 1×1 zoom 0 rysuje pole o szerokości 80 px (zoomy 1 i 2: 40 i 20 px), co
potwierdza też „Pionierhaus” 4×4 o szerokości 318 px. Sprite'y zestawu idą obrót po obrocie, po
`klatki` (z `ANIM`) na każdy: indeks = obrót × klatki + klatka. Zestaw, który ma tyle sprite'ów co
klatek, się nie obraca (dym, flagi). Liczba sprite'ów jest wielokrotnością liczby klatek we
wszystkich 1006 zestawach. Klatka to:
- **u roślin (typ 1):** faza wzrostu z licznika `GELAENDE`, licznik × klatki / 20, czyli licznik / 4
  dla zwykłych 5 faz (policzone na wszystkich wyspach);
- **gdy `ANIM` podaje czas:** klatka animacji, która zmienia się co tyle milisekund. Sąsiednie flagi
  i dymy zaczynają w różnych chwilach. Animacja piany w rzece ma wspólną fazę, a kolejne fale
  przyboju zaczynają się w różnych chwilach zależnie od położenia;
- **w pozostałych:** klatka 0 (np. stos drewna drwala ma 5 klatek bez czasu, pewnie zapas).

**Zestawy grafik.** Obiekt ma od 0 do 3 zestawów (766 obiektów jeden, 106 więcej). Typ zestawu
(policzone na wszystkich 1006):

| Typ | Zawartość |
|---|---|
| 1 | rośliny (drzewa, trawa; klatki to fazy wzrostu) |
| 2 | budynki i inne nieruchome obrazki |
| 5 | drogi |
| 8 | skały, kopalnie |
| 9 | animacje na obiekcie: dym, flagi, śmigła wiatraka, palenisko kowala |
| 10 | animacje wody: rzeki, przybój (rzadko w scenariuszach, pewnie stawiane przez grę) |

- **Przesunięcie:** trzy liczby to punkt w układzie 3D (x, wysokość, y) liczony w polach od pozycji
  obiektu: pierwsza idzie wzdłuż osi x świata, druga w górę (w połowach szerokości pola), trzecia
  wzdłuż osi y. Przy obrocie obiektu przesunięcie obraca się z nim: (dx, dy) → (dy, −dx) na każdy
  krok, tak samo jak ramiona narożników murów (niżej). Sprawdzone na kominach domów, destylarni i
  masztach flag we wszystkich czterech obrotach.
- **Palety:** każdy rekord sprite'a mówi, której pozycji listy `COLORS` używa (wszystkie 3018 list
  sprite'ów wskazują niezerową pozycję, tę samą dla całego zestawu). Kolejność listy nie jest
  kolejnością zestawów: w warsztacie płatnerza (`[88, 107]`) 88 to paleta dymu, a 107 budynku.
- **Kolejność rysowania:** najpierw zestawy innych typów, potem typ 9. Wiatrak ma śmigła w pierwszym
  zestawie, a budynek w drugim, więc kolejność z pliku zasłoniłaby śmigła. Głębokość pikseli
  (formaty z `Z`) mogłaby to rozstrzygać lepiej, ale jeszcze jej nie używamy.
- **Cienie** leżą na ziemi pod wszystkimi obiektami, więc a1503 rysuje je przed obiektami.
  Przy dwóch zestawach jest mniej cieni niż sprite'ów (brzoza ma 6 faz i 5 cieni, pole ziół
  4 obroty i 1 cień): te rysujemy bez cienia.

### Scenariusze (`*.sze`)

Scenariusze leżą w `Scenes/` (multiplayer) i `Languages/<język>/Scenes/` (kampania, gry pojedyncze,
gra bez końca, samouczek): 55 plików. Główny chunk to `ANNO` albo `ANNOADDON1` (pliki dodatku).

| Chunk (w `SCENE`) | Zawartość |
|---|---|
| `HEAD` | 32 B; `u32` szerokość i `u32` wysokość świata w polach (256, 512, 608, 768, 800 albo 1024) |
| `INSEL5` | wyspa jak w plikach wysp; nagłówek to `u16 x, u16 y, u16 szer, u16 wys, u32 numer`, czyli w plikach wysp pozycja (0, 0). Wyspy kampanii i gier pojedynczych są wbudowane (669) |
| `INSELLNK` | `u16 x, u16 y, u16 szer, u16 wys, u32 ?`, potem ścieżka pod `Scenes/`, np. `islands\dschungel\d_128x128_dummy.scp`: wyspa, którą gra losuje przy starcie (360 takich linków, wszystkie wskazują puste szablony) |
| `SPIELER` | gracz: `u32 0, u32 numer gracza`, potem mini-chunki (6 B nazwy, `u16` długość; zamiast niej `0xFF00`, potem długość `u16`, a treść zaczyna się 10 bajtów od nazwy). Gracz ma kilka chunków `SPIELER` z tym samym numerem: pierwszy zawiera `HEAD`, `VOLK`, `ALIAS`, …, kolejne `SEL_0`…`SEL_7`, miasta (`STADT2`), statki (`SCHIFF`), żołnierzy (`SOLDAT`), … |
| `HEAD` (w `SPIELER`) | 108 B: `u32 rodzaj` (8 człowiek, 11 i 12 komputer, 14–17 plemiona, 2 gracz-atrapa 31; przypuszczenie), `u32 pieniądze` (złoto, przypuszczenie: 29 137 człowieka w kampanii 7, 100 000 komputera, 10 000 plemion), `char[64] nazwa`, …, bajt 76: kolor 1–8 (niżej), 0 albo 255, gdy gracz wybiera go na starcie |
| `VOLK`, `ALIAS` | lud (`SPIELER` to osadnicy, `INDIANER`, `MONGOLEN`, `AZTEKEN`, `AFRIKANER`, …) i druga nazwa (`HUMAN`, `COMPUTERPLAYER02`, …) |
| `STADT2` (w `SPIELER`) | miasto: `u16 numer, u16 x, u16 y` (pola świata), potem mini-chunki `HEAD2` (`u32 0, char[32] nazwa`, …, pod 48 maska graczy z bitem właściciela), `ID3` (terytorium), `WARE`, `BAUMAT`, `VK`, `EK`, `PROD` (niżej), `STAT2`, `STST2` (statystyki: zera we wszystkich miastach poza 7, wypełnia je gra) |
| `PROD` (w `STADT2`) | budynki miasta (domy, warsztaty, farmy, rynki, wieże, …): mini-chunki `ENTRY` z `u16 x, u16 y` (pierwsze pole budynku na wyspie; tak jest w 8592 z 8615 wpisów), potem mini-chunki `KONTID` (`u16`, numer magazynu rynku albo kantoru: 1, 2, …, bez powtórzeń w mieście), `CREW` (załoga), `SLICE` (dwie liczby `float` o nieustalonym znaczeniu) |
| `CREW` (w `PROD/ENTRY` lub `PRIVAT` członka załogi) | lista mini-chunków `ENTRY`. Każdy zaczyna się od trzech `u16`: numer jednostki, identyfikator postaci z `Figuren.dat` i prawdopodobnie numer miejsca (0 lub 1). Dalej są mini-chunki, np. `HEAD`, `TASK`, `PRIVAT`. W `PRIVAT` może być zagnieżdżona lista `CREW`. |
| `WARE` (w `STADT2`) | magazyn: 56 rekordów po 8 B, `u16 towar` (zawsze równy numerowi rekordu), `u16 ilość` (tony, przypuszczenie; 1–190 w grze), `u32 0` |
| `BAUMAT` (w `STADT2`) | materiały budowlane (narzędzia, drewno, cegły, marmur, nieużywany) w rekordach jak `WARE`; ilości prawie zawsze 0, zapas jest w `WARE` |
| `VK`, `EK` (w `STADT2`) | sprzedaż i kupno (przypuszczenie): rekordy po 8 B, `u16 ?, u16 towar, u16 ?, u16 ?`, towar 0 to pusta pozycja |
| `WARETYPE` | towary: dla każdego `u16 id` (0–55 po kolei) i niemiecka nazwa zakończona zerem („EISENERZ”, …; „UNUSED” dla wolnych numerów); taki sam we wszystkich 55 scenariuszach |
| `ID3` (w `STADT2`) | terytorium miasta w blokach 8×8 pól jego wyspy: `u16 x, u16 y/2` (zapisana jest połowa numeru wiersza); gdy w drugim słowie jest bit 14, dalej idzie 8 bajtów, po jednym na wiersz, bit `c` to kolumna `c`; bez niego blok należy do miasta cały |
| `SCHIFF`, `SOLDAT` (w `SPIELER`) | `u16 numer, u16 postać (Figuren.dat), u8 gracz, u8 kierunek` (0–15 u statków, 0–7 u żołnierzy; przypuszczenie), 2 B, `float x, float y` (w polach, w środku pola), potem mini-chunki `HEAD`, `WAREN`, `PRIVAT`; nazwa statku jest w jego `PRIVAT`, a `WAREN` to ładunek: na każdą ładownię 8 B, `u16` towar (`WARETYPE`), `u16` tony, 4 B zer |
| `MAIN`, `GUID`, `ROHSTOFF`, `BIGBROTHER`, … | ustawienia, cele; jeszcze nie odczytane |

Sprawdzone na wszystkich 55 scenariuszach: każda wyspa leży w świecie i żadne dwie się nie nakładają.
- **Obiekty wielopolowe:** są zapisane wielokrotnie tym samym rekordem (obiekt 6×6 nawet 24 razy),
  więc rysuję je raz.
- **Wyspy losowe:** zamiast nich a1503 bierze prawdziwą wyspę o tym samym klimacie (z folderu w
  ścieżce) i rozmiarze, zawsze tę samą dla danej pozycji. To nasz wybór, nie losowanie gry. Ich
  liczbę widać w przeglądarce.
- **Orientacja świata:** w widoku izometrycznym oś x świata biegnie w lewo w dół, a oś y w prawo w
  dół (na mapie świata x prowadzi do lewego wierzchołka rombu, y do prawego). Pokazują to mury i
  drogi. Proste odcinki wzdłuż x mają obrót 0 lub 2 (927 i 2 fragmenty muru w środku odcinka), wzdłuż
  y obrót 1 lub 3 (817 i 11). Narożniki murów mają ramiona przy obrocie 0 w +x i +y, przy 1 w +x i
  −y, przy 2 w −x i −y, przy 3 w −x i +y (488 narożników, bez wyjątku). Ich sprite'y łączą się tylko
  w tym układzie: przy osi x w prawo w dół (a1503 do wersji 0.15.0) proste mury i drogi
  rozpadały się na osobne kawałki obrócone o 90°, a żadne przesunięcie numeru sprite'a nie pasowało
  do narożników. Wyspy polarne i tundrowe leżą u góry mapy.
- **Budowle (`PROD2`):** 67 434 rekordy we wszystkich scenariuszach, 401 różnych obiektów, czyli
  drogi polne i brukowane, mury, pomosty, place, domy, farmy i zamki. 86 rekordów ze scenariuszy
  dodatku wskazuje obiekty, które są tylko w `Anlagen.addon` (np. „SiedlerHaus10”,
  „Feldherrenhalle”). a1503 bierze obiekty z `Anlagen.dat` i uzupełnia brakujące z
  `Anlagen.addon`.
- **Zaczepienie obiektów wielopolowych:** budynki farm wypełniają dokładnie kwadratowe miejsca
  między polami, co potwierdza, że obiekt stoi w środku swoich pól.
- **Statki i żołnierze:** leżą na różnych głębokościach mini-chunków `SPIELER`, więc a1503 szuka
  nagłówków `SCHIFF` i `SOLDAT` o znanym układzie (`HEAD` zaraz po pierwszych 16 bajtach). We
  wszystkich scenariuszach jest ich 344 i 2748 (41 rodzajów postaci). Statki stoją na wodzie,
  żołnierze na wysokości swojego pola. Statki na otwartym morzu są rysowane także w widoku z daleka.
- **Miasta (`STADT2`):** jest ich 279 i każde leży na wbudowanej wyspie. Każde terytorium
  zawiera środek swojego miasta i żadne dwa się nie nakładają. W terytoriach leży 67 355 z 67 430
  budynków na wyspach z miastami (99,9%) i wszystkie 1808 flag. Inne odczyty osi y (bez mnożenia
  przez 2, bloki 8×4) obejmują tylko 18–25% budynków przy środkach miast. a1503 szuka miast tak
  jak statków, po nazwie `STADT2`. Nazwy miast stoją nad ich środkami w kolorze właściciela.
- **Towary.** `Texte.dat` nazywa towary w sekcjach `WARE_ROHSTOFF`, `WARE_BEDARF`, `WARE_BAUMAT`
  i `WARE_WAFFEN` (47 nazw) w kolejności towarów z `WARETYPE`, które nie są „UNUSED” (ids 1–23,
  26–39, 41–44, 46–53, też 47). W magazynach miast jest łącznie 80 766 t. Odczyt `VK` i `EK` jako
  sprzedaży i kupna wspiera to, że plemiona „sprzedają” to, czego mają dużo (Mohawk: 50 t wełny,
  sprzedaje wełnę), a „kupują” alkohol, jak w grze. W 151 niepustych rekordach ostatnie słowo jest
  zerem (75 rekordów `VK`, 76 `EK`). Pierwsze i trzecie słowo są jednocześnie niezerowe w 42
  rekordach. Żadne z tych słów nie jest równe zapasowi danego towaru w `WARE` w tym mieście.
  Narzędzie wypisuje je przy towarze. Ich znaczenie pozostaje otwarte.
- **Budynki miasta.** Panel miasta liczy budynki z `PROD`: domy według klasy mieszkańców (z
  `PRODTYPE`) i pozostałe według nazwy z sekcji `[ANLAGEN]` w `Texte.dat` (wiersze `id:nazwa`, np.
  „501:Pioneer house”). Pomija ulice, mury, place, ozdoby, stragany, ruiny i przyrodę. Każdy dom i
  warsztat w terytorium miasta jest na jego liście (brakuje 1 farmy na całą grę). Liczby
  mieszkańców w danych scenariuszy nie znalazłem.
**Porównanie scenariuszy.** `scenario-diff` dopasowuje graczy po numerze, miasta po numerze
gracza i miasta, a budynki po lokalnej kotwicy. Gdy numer miasta się powtarza, dochodzi
współrzędna świata. Gdy klucz nadal jest niejednoznaczny, raport oznacza grupę. Numer miasta
do filtra `--city GRACZ MIASTO` podaje polecenie `scenario`.

Pola terytorium są porównywane względem wyspy. Nazwy towarów służą do dopasowania magazynów
i wpisów `VK` oraz `EK`. Raport zestawia surowe słowa handlu ze stanem magazynu. Kolejność
wpisów z tym samym towarem nie wpływa na porównanie. `SLICE` jest zapisywany w raporcie jako
wartości dziesiętne i surowe bity, a załogi zachowują zagnieżdżenia. Sprawdzono porównanie
każdego z 50 angielskich scenariuszy z samym sobą. W 12 z nich numery miast powtarzają się
u przynajmniej jednego gracza.

W widoku scenariusza L przełącza kotwice rekordów miasta. Złoty znacznik oznacza `SLICE`,
niebieski `CREW`, a zielony `KONTID`. Pod kursorem widać zachowane wartości. Położenie
znacznika pochodzi z kotwicy budynku. Funkcja wartości `SLICE` pozostaje do potwierdzenia.

- **Załogi i `SLICE`.** We wszystkich 55 scenariuszach jest 251 budynków z załogą (462 wpisy
  bezpośrednio w budynkach i 292 w zagnieżdżonych listach) oraz 290 wpisów `SLICE`. Polecenie
  `a1503-tool scenario` wypisuje te dane przy współrzędnych budynków na wyspie.
  We wszystkich 211 dwuosobowych załogach budynków trzecie pole ma wartości 0 i 1, w tej
  kolejności. W jednoosobowych załogach budynków występują obie wartości, a we wszystkich
  zagnieżdżonych załogach jest jeden wpis z wartością 0. To wskazuje na numer miejsca w załodze.
  Wartości `SLICE` są stałe dla danego typu i obrotu budynku z dokładnością do 0,0001 pola.
  Dla 13 typów o kwadratowym obrysie i pałacu doży (`3957`, 6×5) tworzą punkt obracany wokół
  środka obrysu w obrocie zerowym. Aztecki budynek wojskowy (`3402`, 5×4) ma dla obu par
  przeciwnych obrotów ten sam środek (2,25, 2,25), przesunięty względem środka obrysu. Funkcja tego punktu
  w grze pozostaje nieustalona.
- **Granice** to krawędzie pól terytorium (przy polu spoza terytorium), rysowane na wysokości
  narożników terenu w kolorze właściciela. Terytorium obejmuje też przybrzeżną wodę.
- **Kolory graczy.** Gra pozwala wybrać jedną z 8 flag w kolejności z `Data/Startup.dat`: niebieski,
  czerwony, żółty, turkusowy, pomarańczowy, zielony, fioletowy, biały. Wartości RGB są zmierzone na
  tarczach wyboru koloru (`ToolGfx/Startup.tex`, `FARBSCHILDER_MULTI`) i rozjaśnione tak, żeby
  najsilniejszy kanał miał 255. Bajt koloru w `HEAD` liczę od 1 (przypuszczenie): występuje
  wartość 8, a małe tarcze mają 9 pól, z których pierwsze jest szare. 85 z 413 graczy ma kolor
  zapisany w pliku. Pozostali (gry bez końca, plemiona) dostają kolor według numeru gracza (nasz
  wybór).
- **Kolor gracza na flagach:** w `Anlagen.dat` ma go tylko paleta „Flagge01_01” w postaci 25 czysto
  zielonych odcieni. Używa jej 30 zestawów flag na kantorach, zamkach, murach i stoczniach. Żadna
  inna paleta pliku nie ma więcej niż 4 takich odcieni, a same budynki koloru gracza nie mają.
  Plemiona mają własne flagi w stałych kolorach. a1503 zastępuje zielenie kolorem gracza, w
  którego terytorium stoi flaga, zachowując ich jasność. Statki i żołnierze biorą kolor swojego
  gracza.

### Postaci (`Figuren.dat`)

Plik jest zbudowany jak `Anlagen.dat`. `FigurenHeader.dat` to tylko jego początek (główny chunk
podaje długość całego pliku).

| Chunk | Zawartość |
|---|---|
| `FIGUREN` | 368 wpisów `ENTRY` (`u32 0, u32 id postaci`) |
| `HEAD` | 16 albo 20 B: `float ?` (statki 0,1–0,125, żołnierze 0,2), `float` prędkość (jednostka nieznana; w `Figuren.classic` prędkość z poradnika podzielona przez 1000), dalej nieznane |
| `LOGIC` | 44 B; u statków bajt 17 (zawsze 50) przypuszczalnie tony na ładownię, 19 liczba ładowni, 21 utrzymanie, `u16` pod 22 złoto, od 32 ilości towarów z `BAUWARE` w ich kolejności, 38 najwięcej dział; `u16` pod 30 przypuszczalnie wytrzymałość, reszta nierozpoznana |
| `BAUWARE` | nazwy towarów potrzebnych do budowy, każda zakończona zerem |
| `FORSCHTYPE` | nazwa wymaganego badania, np. `MITTLERES_HANDEL`; brak chunku: bez badania |
| `WARE` | typ budowanej jednostki, np. `HANDELSCHIFF1`–`3`, `KRIEGSCHIFF1`–`3`. Postaci 391 (bez ceny) i 1509 powtarzają typ innego statku, dlatego bierzemy pierwszą z ceną |
| `PATH` | folder grafik, np. `Schiffe\KleinesSchiff\` albo `SoldatReiter\` |
| `COLORS` | własne palety postaci (`ENTRY`: `u32 0, u32 numer`, `BODY`, …) |
| `HAEUSER` | jeden `ENTRY` na animację: `u16 akcja` (0 stanie, 1–3 drobne ruchy w miejscu jak drapanie się albo kołysanie, 4 chodzenie albo płynięcie, 5 bieg albo pchanie, 7 pasienie się, 12–16 walka, 17 śmierć), 14 B, potem `ANIM` (`u16 ?, u16 klatki na kierunek, u16 ms na klatkę`, …), `GFXDATA` (nazwa źródła, np. `Stehen\…`) i `TEXTURES` dla zoomów 0, 1, 2 (rekordy jak w `Anlagen.dat`) |
| `TEXTURES` (3×) | piksele zoomów 0, 1, 2 |

- **Kolejność sprite'ów (przypuszczenie):** kierunek po kierunku, po `klatki` na każdy. Statki mają
  16 kierunków po 1 klatce, ludzie 8 kierunków po 16 klatek.
- **Palety:** rekord sprite'a wskazuje paletę postaci (pole pod bajtem 4, jak w `Anlagen.dat`).
  75 postaci używa innej palety niż pierwsza, np. lancknecht ma wszystkie sprite'y w drugiej. Do
  wersji 0.11.0 a1503 brał zawsze pierwszą, więc te postacie były kolorowym szumem.
- **Ruch w miejscu (nasz wybór):** żołnierz stoi (akcja 0, zapętlona) przez 3–9 s, potem raz
  odgrywa jeden ze swoich drobnych ruchów (akcje 1–3; ma je 52 postacie), i tak na zmianę. Każdy
  żołnierz ma własny rytm. Jak często robi to gra, nie wiadomo. Statki mają po 1 klatce, więc
  stoją.
- **Ruch otoczenia.** Piesi (`298`, `299`, `301`, `302`, `304`) ruszają z dróg położonych
  w granicach miast. Na kwadrat 12×12 pól przypada najwyżej jedna trasa o długości od 3 do 8 pól.
  Piesi przechodzą przez połączone drogi i wzdłuż przęseł mostów, korzystając z tej samej sieci
  co transport towarów. Trasy są przeliczane po zmianach na wyspie.
  Pieszych, zwierzęta lądowe i wieloryby widać z bliska w widoku izometrycznym. Ich sprite'y
  są rysowane według tej samej głębokości co budynki, bez koloru właściciela. Akcja 4 odpowiada
  za ruch. Pozycję wylicza czas gry, więc pauza zatrzymuje ruch, a zmiana tempa go przyspiesza.
  To animacja otoczenia bez wpływu na zapisy, transport i gospodarkę.
- **Kolor gracza:** części w kolorze gracza są czysto zielone. a1503 zastępuje je kolorem gracza
  (wyżej, przy scenariuszach), zachowując jasność.

**Obrót widoku.** Widok obraca się o ćwierć obrotu (Q, E albo złote strzałki przy mapie świata):
przy każdej ćwiartce zgodnie z ruchem wskazówek zegara to, co leżało w prawo w dół, leży potem w
lewo w dół. Wszystkie przeliczenia ekran ↔
świat idą przez kamerę, więc mapa świata, kliknięcia, granice i nazwy działają w każdym obrocie.
- **Teren:** tekstury pól leżą płasko na ziemi, więc obracają się razem z nią. Zmienia się tylko
  kolejność rysowania od tyłu do przodu (głębokość to x + y po obróceniu), więc siatki terenu są
  budowane na nowo (ok. 50 ms dla kampanii 7).
- **Obiekty** pokazują sprite swojego obrotu plus obrót widoku: krok obrotu obiektu obraca go na
  ekranie tak jak ćwiartka obrotu widoku. We wszystkich czterech obrotach mury, drogi i budynki
  łączą się poprawnie, a dym wychodzi z kominów. Atlas sprite'ów powstaje na nowo
  (ok. 0,5 s przy zoomie 0).
- **Postacie** obracają się o ćwierć swoich kierunków (2 z 8 u żołnierzy, 4 z 16 u statków; kierunek
  obrotu to przypuszczenie, jak kolejność kierunków).
- `--turn N` zaczyna z widokiem obróconym o N ćwiartek.

**Wydajność.** Daleko (pole węższe niż 12 px) każda wyspa jest rysowana jako jeden obrazek
zrobiony raz przy zoomie 4, razem z obiektami. Bliżej teren dzieli się na kawałki 32×32 pól i tylko
widoczne są przeliczane i rysowane. `--benchmark N` rysuje N klatek, przesuwając mapę, a
`A1503_PROFILE=1` wypisuje czas CPU mapy co 60 klatek.

### Budowanie (menu i reguły)

**Menu budowy** pochodzi z `Texte.dat`:
- **Zakładki:** `[TOOLTIP:BAUMENU_EX]` podaje ich nazwy w kolejności: budynki publiczne, place i
  drogi, farmy, rzemiosło, wybrzeże, kopalnie, wojsko i ozdoby. Ozdoby nie mają własnej listy.
- **Przyciski:** `[TOOLTIP:BAUMENU_<zakładka>]` wymienia je w kolejności menu, każdy wiersz
  dwukrotnie. Wiersz może kończyć się na `\n%d0 Settlers`, czyli klasie, której budynek wymaga.
- **Dopasowanie do obiektów:** nazwy przycisków dopasowuję do obiektów przez `[ANLAGEN]`, biorąc
  tylko obiekty z `INFRAMIN` (progiem budowy) i grafiką. „<nazwa> II” i „<nazwa> III” to drugi i
  trzeci obiekt o nazwie <nazwa> (poziomy kontoru i głównego rynku, w `[ANLAGEN]` nazwane tak samo).
  Nazwa nieznaleziona trafia do jedynej nazwy z `[ANLAGEN]` o tym samym ostatnim słowie i podobnym
  początku pierwszego („Fishing hut” → „Fisherman's hut”, „Sugarcane plantation” → „Sugar
  plantation”). Tak dopasowuje się 104 ze 119 przycisków. 13 kolejnych ma w `[ANLAGEN]` całkiem inną
  nazwę; przypisałem je ręcznie po rodzaju (`PRODTYPE`) i nazwie obiektu, według zakładki i miejsca w
  menu (to samo w każdym języku): „House” → domy pionierów 501–509, „Aristocrat's house” → 580–583,
  „Small tavern” → „Tavern” 1335, „Marketplace 1/2” → 2550/2551, „Medicinal herb plantation/field” →
  823/744, „Sugarcane field” → 724, „Rum distillery” → „Distillery” 1013, „Tobacco manufactory” →
  1008, „Rope maker” → 1030, „Whale oil manufactory” → 1028, „City wall” → „Wall” 2240 (stawiany
  kawałek po kawałku; murów nie łączę jeszcze w narożniki). Papierni i drukarni nie ma w
  `Anlagen.dat` ani w `Anlagen.addon`, więc tylko te dwa przyciski są szare (117 ze 119).
- **Ikony:** `Data/Fenster.dat` (skrypt, z którego zbudowano `fenster.tex`) opisuje arkusze
  `THUMBNAIL<zakładka>`: ikony 50×50, „Segments: 3, n”, czyli n wierszy po 3 stany (zwykły,
  podświetlony, szary), w `fenster.tex` jeden po drugim. Część wierszy to puste cegły. Pozostałe
  należą po kolei do przycisków zakładki, co sprawdziłem na oko na wszystkich 147 ikonach (garbarnia,
  chata tkacza, tkalnia, farbiarnia, ...). Puste wiersze: drogi 2, 3, 7, 9–11; warsztaty 1–3, 10, 11,
  15, 19, 23; wybrzeże 3, 6, 7; kopalnie 3, 7, 10, 11, 14, 15; wojsko 3, 10 (armata na wale, bez
  przycisku), 11, 19; farmy 31 (fontanna, bez przycisku). Po odjęciu ich liczba ikon w każdej
  zakładce równa się liczbie przycisków (program to sprawdza przy wczytaniu). Ikona zakładki to
  pierwsza ikona jej arkusza.

**Reguły stawiania** wyprowadziłem z 8615 budynków większych niż jedno pole we wszystkich
scenariuszach:
- **Pola budynku:** pozycja to pierwsze pole budynku. Budynek zajmuje `rozmiar_x × rozmiar_y` pól,
  a po nieparzystym obrocie `rozmiar_y × rozmiar_x`. Przy tej regule budynki gry nakładają się tylko
  na 48 polach, przy pozostałych na 308–957. Według niej teraz rysuję też obrócone budynki
  nieprostokątne (wcześniej były przesunięte o pół pola).
- **Teren:** budynki lądowe stoją na lądzie (`HEIGHT` ≥ 48) i na płaskim terenie, czyli wszystkie
  pola mają jedną wysokość. Tak stoi 95% budynków gry.
- **Przyroda:** pod żadnym budynkiem nie ma roślin, więc gra je usuwa (`ROHSTOFF`, `ROHSTWACHS`:
  drzewa, trawa, zboże). Kamienie, skały, klify i jaskinie zwierząt (`STEIN`, `FELSEN`, `KLIPPE`,
  `TIERHOEHLE`) blokują budowę: mimo że jest ich ponad 90 tysięcy, leżą pod budynkami gry tylko 92
  razy.
- **Inne budowle:** budynki i drogi (`PROD2`) się nie nakładają.
- **Wybrzeże:** budynki przybrzeżne mają osobne reguły (niżej).
- **Sprawdzenie na grze:** z 8241 budynków lądowych scenariuszy reguły pozwalają postawić 7567 (92%)
  dokładnie tam, gdzie stoją. Pozostałe dotykają innych budowli (484), stoją na krawędzi płaskowyżu
  (112) albo na kamieniach (77). Gra jest więc w tych miejscach łagodniejsza.

**Wejścia do budynków.** Klawisz **I** pokazuje wejścia zaznaczonego lub projektowanego budynku.
Turkusowe punkty pochodzą z danych budynku, zielone dojścia stykają się z drogą, a złote kończą się
poza siecią drogową. Przytrzymaj **Ctrl** podczas ustawiania budynku. Spośród dozwolonych obrotów
podgląd wybierze ten z największą liczbą połączeń z drogą, jeśli może poprawić bieżące ustawienie.
[Klawisz Ctrl i dojścia](https://anno-capsu.netlify.app/1503/colony_development.html)

**Drogi** (`PRODTYPE STRASSE`) ustaliłem na 33 000 polach dróg w scenariuszach. Element i obrót
pola drogi wynikają z tego, którzy z czterech sąsiadów (+x, +y, −x, −y) są drogami. Tak samo jest dla
dróg polnych (`Feldweg…`) i brukowanych (`Pflasterstrasse…`):

| Sąsiedzi | Element | Obrót |
|---|---|---|
| +x i −x / +y i −y | prosty (kilka podobnych, wybór według pola) | 0 / 3 |
| jeden: +x, +y, −x, −y | koniec (`Endstueck`) | 0, 3, 2, 1 |
| narożnik: +x+y, +y−x, −x−y, −y+x | zakręt (`Kurve`) | 0, 3, 2, 1 |
| trzech: bez −y, −x, +y, +x | skrzyżowanie T (`TKreuzung`) | 0, 1, 2, 3 |
| czterech | skrzyżowanie (`Kreuzung`) | 0 |

Każdy wiersz dotyczy co najmniej 90% pól drogi o takim sąsiedztwie, a cała tabela zgadza się
z 93% pól dróg w grze (38 189 z 40 939). Nowe pole drogi i jego sąsiedzi tego samego rodzaju
dostają elementy według tabeli.

**Terytorium i koszty.**
- **Terytorium:** budynek musi stać w całości na terytorium miasta gracza-człowieka (`HEAD` gracza:
  rodzaj 8). Wcześniej stwierdziłem, że budynki gry leżą w terytoriach swoich miast.
- **Koszty:** złoto (`HEAD` obiektu, `u16` od bajtu 8) pobiera się od gracza, a narzędzia, drewno,
  cegły i marmur (bajty 3–6) z magazynu tego miasta. Towary znajduję po nazwach `WERKZEUG`, `HOLZ`,
  `ZIEGEL` i `MAMOR` w `WARETYPE` scenariusza.
- **Brak środków:** gdy czegoś brakuje, podgląd mówi, czego i ile.

**Budynki przybrzeżne** (kontor `KONTOR`, chata rybaka `FISCHER`, stocznie `WERFT`, wielorybnik
`WALFAENGER`) wyprowadziłem z 286 takich budynków w scenariuszach. Stoją częściowo na plaży,
częściowo w morzu:
- **Strona morza** zależy od obrotu: +y dla 0, +x dla 1, −y dla 2, −x dla 3.
- **Ląd, potem woda:** idąc od tyłu ku morzu, każda linia pól to najpierw ląd, potem woda, nigdy
  znów ląd (wszystkie poza jednym).
- **Plaża:** ląd pod nimi to zawsze plaża, `HEIGHT` dokładnie 48.
- **Przód w wodzie:** przedni rząd jest cały w wodzie (92%).
- **Ląd za plecami:** pole tuż za tylnym rzędem jest lądem (wszystkie poza jednym). Niektóre stoją
  więc całe na płyciźnie, tyłem do plaży.

Z 286 budynków gry reguły pozwalają postawić 260 (91%) tam, gdzie stoją. W menu budynek sam obraca
się przodem do morza, jeśli w wybranym obrocie nie pasuje.
Kontor poza terytorium zakłada nowe miasto (niżej).

**Kopalnie rudy.** W menu górnictwa wybierz **Ore mine** lub **Large ore mine**.
W przybliżeniu złote kwadraty pokazują stanowiska. Najedź na znacznik, a podgląd dopasuje obrót
kopalni. Cały obrys musi być na lądzie i na ziemi gracza, bez kolizji z innymi budowlami.
Kopalnia może stanąć na stoku i zachowuje elementy skał `FELSEN`, `KLIPPE` i `STEIN`.
W 25 z 26 kopalń o położeniu i obrocie zgodnych ze znacznikiem wysokość obiektu odpowiadała
najniższemu polu obrysu. Tę regułę stosuje a1503 przy nowej budowie.

Po ukończeniu badania wybierz **Large ore mine** i kliknij obrys małej kopalni. a1503 pobiera pełny
koszt nowego obiektu i zachowuje miejsce, obrót, wysokość, lokalny zapas rudy oraz ustawienia pracy.
Przy rozbudowie `1205` przechodzi w `1216`, a `1210` w `1217`. Cykl produkcji zaczyna się od nowa.
Można też wybrać **Upgrade ore mine** w panelu własnej małej kopalni. Panel pokazuje brakujące
warunki, a po najechaniu na dostępny przycisk podaje koszt.
Pomoc z instalacji opisuje automatyczny obrót i możliwość rozbudowy
(`help/Bergwerke_und_Minen.htm`, `help/Erzvorkommen.htm`).

W nowych grach do wstępnego wyboru stanowiska służy `BERGWERK2` na wyspach poza klimatem polarnym.
Od wersji zapisu 20 a1503 modeluje płytki zapas na wyspach spoza klimatu polarnego. Wystąpienie
typu 390 musi mieć dokładnie jedno najbliższe stanowisko w promieniu czterech pól. Dwa wystąpienia
wskazujące to samo stanowisko albo remis odległości pozostawiają je bez przypisanego zapasu.
Dodatnia surowa wartość w przypisanym rekordzie jest przyjmowana jako początkowa liczba ton.
To reguły modelu a1503. Surowe flagi i typ surowca wymagają weryfikacji. W diagnostyce 464 plików
wysp model przypisał 1041 z 1652 wystąpień. W 50 scenariuszach angielskich powiązał 944 stanowiska,
w tym kotwicę jednej z 33 już stojących kopalń rudy. Ta mała zgodność ogranicza interpretację wyniku.

Każda wyprodukowana tona zmniejsza płytki zapas. Mała kopalnia po jego wyczerpaniu przestaje
produkować, a duża przechodzi na głębokie wydobycie. Istniejący zapas w budynku nadal można odebrać.
Pozostała ruda należy do stanowiska i jest odtwarzana z dziennika gry także po rozbiórce i odbudowie.
Na stanowiskach bez przypisanego zapasu wydobycie przebiega według dotychczasowych reguł.

Wciśnij M, aby zobaczyć czerwone znaczniki wyczerpanych stanowisk, lub K, aby przejść do następnej
własnej małej kopalni po wyczerpaniu złoża. Podgląd budowy i panel kopalni pokazują pozostałą rudę,
a przegląd miasta podaje liczbę wyczerpanych małych kopalń.

**Pozostałe surowce górskie.** Od wersji zapisu 21 budowa wymaga oznaczonego stanowiska i stosuje
zapisany obrót. Kamieniołom może stanąć w każdym klimacie. Sól wymaga tundry lub północy, marmur
północy, złoto dżungli lub stepu, a kamienie szlachetne stepu. Zakresy opisuje pomoc instalacji
(`Steinbruch.htm`, `Salzbergwerk.htm`, `Marmorsteinbruch.htm`, `Goldvorkommen.htm`, `Edelsteinmine.htm`).
W a1503 dla tych czterech surowców wymagane jest również jednoznaczne przypisanie wystąpienia
górniczego. Typ budynku określa wydobywany towar. Znaczenie typu surowca w samym rekordzie
pozostaje otwarte. Wydobycie innych towarów nie pomniejsza płytkiego zapasu rudy.

Rozbiórka obiektu obecnego w scenariuszu zachowuje jego stanowisko i rodzaj surowca. Odbudowa
tego samego rodzaju może wykorzystać zachowane położenie z właściwym obrotem także wtedy, gdy
dane nie zawierają pasującego znacznika. Nadal obowiązują zwykłe wymagania własności, kosztu,
terenu i wolnego obrysu. W 50 sprawdzonych scenariuszach angielskich zachowano 38 stanowisk
kamienia, 27 soli, 8 złota i 5 kamieni szlachetnych.

Shift+M zmienia filtr w przeglądzie. Przy budowie złote znaczniki oznaczają zgodny surowiec i
klimat, a szare pokazują, dlaczego stanowisko się nie nadaje. Raport `deposits --sites` wypisuje
stanowiska i pasujące opcje zgodnie z modelem. Eksport `island ... --mining` pokazuje złote
stanowiska, zielone przypisania wystąpień do stanowisk, turkusowe wystąpienia i różowe stanowiska
budynków ze scenariusza.

**Rysowanie dróg.** Kliknij pierwsze pole i przeciągnij do celu. Podgląd pokazuje prosty odcinek
lub trasę z jednym zakrętem. Przytrzymaj Shift, aby zmienić stronę zakrętu. Niebieskie pola to
istniejąca droga, zielone można dobudować, a czerwone są za przeszkodą lub poza budżetem.
Panel pokazuje łączny koszt zielonych pól. Puszczenie przycisku buduje ciągły, dostępny fragment
i zapisuje go jako zwykłe akcje budowy.

**Burzenie.** Kliknięcie usuwa podświetlony budynek, drogę albo roślinę na własnym terytorium.
Przeciągnięcie zaznacza prostokąt i podświetla drogi i rośliny do usunięcia. Puszczenie przycisku
zatwierdza operację. Budynki, skały, pomosty i mosty pozostają poza czyszczeniem obszarowym.
Esc i prawy klik anulują zaznaczenie. [Instrukcja gry, s. 28](https://www.mogelpower.de/manuals/Anno_1503_Manual.pdf#page=26)

**Sadzenie.** Wybierz pole uprawne albo las. Kliknięcie obsadza jedno pole, przeciągnięcie zaznacza
prostokąt i pokazuje pola, które można obsadzić, wraz z kosztem. Puszczenie przycisku zatwierdza
sadzenie na dostępnych polach. Przeszkody i granice terytorium mogą zostawić luki w prostokącie.
Esc i prawy klik anulują podgląd.

**Pomosty.** Przedłuż drogę polną lub brukowaną na sąsiednie pole wody w granicach miasta. Narzędzie
stawia drewniany lub kamienny pomost, obraca go w stronę drogi albo poprzedniego pomostu i pokazuje
jego koszt. Pomosty można stawiać po jednym polu, przeciągać jak drogi oraz burzyć. Zapis gry
przechowuje wybrany element. W 55 scenariuszach wszystkie 870 drewnianych i 276 kamiennych
pomostów ma pokład na wysokości `48`, niezależnie od wysokości terenu pod nimi.

**Mosty.** Przedłuż drogę polną na pierwsze pole wody, aby narzędzie zaproponowało drewniany most,
jeśli znajdzie drugi brzeg. W menu dróg można też wybrać „Grand bridge” i ustawić kierunek klawiszem
T przed kliknięciem pierwszego pola wody. a1503 przyjmuje przęsła od 2 do 4 pól wody między
brzegami o wysokości `48`, na tej samej wyspie i w granicach jednego miasta. Podgląd pokazuje
pełny koszt. Gra stawia, rozbiera i odtwarza z zapisu cały nowo zbudowany most jako jedną akcję.
[Instrukcja gry, s. 30](https://www.mogelpower.de/manuals/Anno_1503_Manual.pdf#page=28)

### Badania cywilne

W trybie gry kliknij własną szkołę lub uniwersytet. Miasto gromadzi wiedzę do limitu
z `BGruppen.dat` (`Wissen`). Szkoła w mieście z 170 osadnikami ma limit 25 punktów, a przy
200 mieszczanach limit wzrasta do 50. Koszt badania to 30 punktów wiedzy i 200 złota.
[Poradnik, limity wiedzy](https://anno-capsu.netlify.app/1503/research) · [Koszty badań](https://anno-capsu.netlify.app/1503/research_trees)

W a1503 miasto zdobywa punkt co 30 sekund gry, a opłacone badanie trwa 60 sekund.
Usunięcie ostatniej szkoły lub uniwersytetu wstrzymuje pracę do czasu odbudowy. Ukończone badanie
odblokowuje mosty kamienne we wszystkich miastach gracza. Przedłuż brukowaną drogę na wodę, aby
narzędzie zaproponowało most kamienny, gdy po drugiej stronie jest brzeg w jego zasięgu.

Tkalnia (`1005`) wymaga osobnego badania za 20 punktów wiedzy i 300 złota. W a1503 trwa ono
60 sekund gry. Obecny model a1503 prowadzi jeden projekt naraz dla całego gracza.
Po ukończeniu tkalnia staje się dostępna w warsztatach we wszystkich miastach gracza, z zachowaniem
wymagań populacji i budowy. Chaty tkaczy pozostają dostępne według swoich zwykłych zasad.
Pomoc dołączona do instalacji (`help/Weberei.htm`) opisuje wymóg zbadania tkalni.

Duża kopalnia rudy (`1216` i `1217`) wymaga 40 punktów wiedzy i 500 złota. W a1503 badanie
trwa 60 sekund gry. Ukończenie odblokowuje oba warianty w menu górnictwa, z zachowaniem reguł
umiejscowienia i kosztów budowy. Wymóg badania opisuje pomoc dołączona do instalacji
(`help/Grosse_Erzmine.htm`). [Koszty badań](https://anno-capsu.netlify.app/1503/research_trees)

Od wersji 27 dochodzą Medium trader (25 punktów wiedzy, 400 złota) i Large trader (50 punktów,
800 złota, po średnim). Odblokowują średni i duży statek handlowy w dużej stoczni. Oba trwają 60 sekund.
[Koszty badań](https://anno-capsu.netlify.app/1503/research_trees)

Panel badań ma filtry All, Ready, Locked i Done. Ready uwzględnia wybraną instytucję,
wiedzę, złoto, wymagania wstępne i zajęcie projektu. Locked pomija temat już trwający oraz ukończone.
Góra/dół wybiera temat, Home/End pierwszy lub ostatni. Strzałki pod kartami, lewo/prawo,
Page Up/Page Down i kółko zmieniają stronę przy kursorze nad panelem. Enter rozpoczyna wybrany
widoczny temat po sprawdzeniu warunków. Cztery dodatkowe tematy kończą się po 60 sekundach gry.

Show prerequisite przechodzi do badania wymaganego wcześniej. Show active research wybiera
miasto i instytucję rzeczywiście prowadzącą aktywny projekt; przy braku instytucji otwiera miasto
potrzebujące odbudowy. Przejścia nie kupują badań. Back to city lub Escape wracają do miasta,
a Locate school pokazuje wybraną instytucję na mapie. Zmiana filtra lub strony nie zmienia projektu.

Szkoła może rozpocząć temat wymagający uniwersytetu, jeżeli leży w zasięgu własnego uniwersytetu
tego samego miasta. Samo posiadanie odległego uniwersytetu nie wystarcza do startu w tej szkole.
Pomoc lokalnej instalacji opisuje ten dostęp w `help/Forschung.htm`. Przycisk University pod listą
prowadzi do wspierającego lub najbliższego własnego uniwersytetu tego miasta.

Panel pokazuje rzeczywisty stan projektu miasta, pasek postępu, brakujące środki i powód pauzy.
Oglądanie aktywnego projektu przez szkołę poza zasięgiem nie zatrzymuje go ani nie zmienia opisu
na pauzę. Obecna symulacja nadal nalicza wiedzę miastu i prowadzi jeden projekt gracza;
po starcie pracy nie wiąże z konkretną szkołą. To ograniczenie modelu, wymagające porównania
z działającą instalacją. Dziennik zapisuje miasto, a wcześniejsze zapisy zachowują dotychczasowe
odtwarzanie kosztów i czasu.

| Badanie | Wiedza | Złoto | Wymagania |
| --- | ---: | ---: | --- |
| Studnia | 5 | 50 | Szkoła lub uniwersytet |
| Głęboka studnia | 20 | 200 | Studnia i uniwersytet |
| Straż pożarna | 5 | 50 | Studnia oraz szkoła lub uniwersytet |
| Biblioteka | 60 | 2000 | Uniwersytet |

Studnia i głęboka studnia korzystają z jednego przycisku w zakładce rolnictwa. Po ukończeniu
badania głębokiej studni kliknij istniejącą studnię, aby rozbudować ją za pełny koszt nowej.
W a1503 studnie dodają odpowiednio 20 i 40 p.p. żyzności do pól uprawnych w zasięgu budynku
według `Anlagen.dat`. Na jednym polu działa najwyższa premia, a żyzność nie przekracza 100%.
Wydajność uprawy zależy od sumy żyzności jej dojrzałych pól. Panel gospodarstwa pokazuje wynik.

Jedna zbudowana biblioteka podnosi limit wiedzy o 10 w każdym własnym mieście z miejscem do badań
i dodatnim limitem z populacji. Kolejne biblioteki utrzymują jedną premię. Utrata ostatniej ją usuwa.
Badanie wymagające uniwersytetu wznawia się po jego odbudowie. Straż pożarna jest dostępna do budowy
po badaniu w zakładce budynków publicznych.
Pomoc instalacji opisuje budynki w `help/Brunnen.htm`, `help/Tiefer_Brunnen.htm`,
`help/Feuerwehr.htm` i `help/Bibliothek.htm`. [Koszty i zależności badań](https://anno-capsu.netlify.app/1503/research_trees)

### Choroby i lekarze

Badanie **Doctor** kosztuje 50 punktów wiedzy i 200 złota. Odblokowuje lekarza (`1337`),
plantację ziół (`823`) i pole ziół (`744`). **Faster healing** kosztuje 60 punktów i 500 złota
oraz wymaga ukończonego badania lekarza i uniwersytetu. Oba badania trwają 60 sekund gry.
[Koszty i zależności badań](https://anno-capsu.netlify.app/1503/research_trees)

W a1503 co 15 minut gry miasto mające co najmniej 50 mieszkańców może mieć jeden chory dom,
a od 100 mieszkańców dwa. Przy aktywnej chorobie nie zaczyna się nowa fala w tym mieście.
Choroba trwa do 120 sekund, zmniejsza liczbę mieszkańców i wstrzymuje zmianę klasy domu.
Komunikat na dole ekranu podaje liczbę chorych domów, a panel pokazuje stan wybranego domu.
Klawisz J centruje kamerę na kolejnym chorym domu. Po ostatnim wraca do pierwszego.

Co 10 sekund lekarz może wyleczyć dom w swoim zasięgu, do którego prowadzi otwarte dojście.
Pobiera tonę ziół od dostępnego producenta albo z magazynu miasta przez dostępny rynek lub
kontor. Badanie szybszego leczenia pozwala obsłużyć w tym samym czasie dwa domy za jedną tonę.
Progi ludności i czasy przebiegu choroby to reguły symulacji a1503.

### Pożary i straż pożarna

Pasek u dołu mapy pokazuje liczbę płonących domów. Wciśnij **F**, aby przenieść widok do pożaru.
Z bliska widać płomienie i strażaka, a panel domu pokazuje czas do zawalenia. Panel straży pokazuje,
czy załoga jest gotowa, w drodze, gasi pożar, wraca lub czeka na przejście.

Co 10 minut gry, przy braku aktywnego pożaru, a1503 wybiera dom pionierów lub osadników w jednym
z własnych miast z co najmniej ośmioma domami. Wybór zależy od czasu i współrzędnych. Po 20 sekundach
ogień może przejść na jeden dom tego samego miasta przylegający bokiem. Łańcuch obejmuje do trzech
domów. Co 10 sekund płonący dom traci mieszkańca, a po 65 sekundach się zawala. Rozbiórka płonącego
domu usuwa źródło ognia. Czas i limity są regułami a1503.

Straż wysyła jedną załogę do osiągalnego pożaru w zasięgu stacji (`Anlagen.dat`). Dojście jest możliwe
drogą, mostem lub wolnym polem lądu. Gaszenie trwa sześć sekund pracy. Czas przejścia i gaszenia
podlega pauzie oraz tempu gry. Po zmianie trasy załoga może zawrócić lub poszukać dojścia do stacji.
Pomoc instalacji opisuje zdarzenie w `help/Feuer.htm` i budynek w `help/Feuerwehr.htm`.
[Pożary i zasięg straży](https://anno-capsu.netlify.app/1503/colony_development.html)

### Zakładanie miast

Kontor postawiony na brzegu ziemi, która nie należy do żadnego miasta, na wyspie bez miasta gracza,
zakłada nowe miasto. Terytorium ustaliłem na 43 miastach scenariuszy, które mają kontor i nie mają
rynku. Pojedynczy kontor (I albo II) daje zwykle 1976 pól w ramce 50×50 (mniej tylko przy krawędzi
wyspy), czyli:

- **Koło:** należą do miasta wszystkie pola wyspy (także woda), których środek leży najwyżej 25 pól
  od środka kontoru (1976 pól, 0 różnic).
- **Sąsiedzi:** pola innych miast zostają przy nich.

Tak wychodzi co do pola terytorium 36 z 43 takich miast; pozostałe mają po kilka pól więcej.

Złoto płaci gracz, a materiały na pierwszy kontor dostarcza jego statek. a1503 wymaga, by statek
z pełnym kompletem materiałów był w promieniu 16 pól od kontoru. Gdy ma za mało zapasów, podgląd
budowy pokazuje, czego brakuje. Po budowie reszta ładunku trafia do nowego magazynu.
[Poradnik gry, wymagania budowy](https://anno-capsu.netlify.app/1503/colony_buildings)

**Na początku gry** (Singleplayer, `Single_01`) gracz nie ma miasta, tylko statek. Widok startuje
nad statkiem, a panel boczny podpowiada, jak założyć miasto, i pokazuje ładunek statków gracza
(np. „Jana: 60t Wood, 30t Food, 60t Tools”). Kliknięcie statku pokazuje jego stronę (nazwa, kurs,
ładownie z ikonami towarów), a prawy klik w morze wysyła go tam.

Miasto bierze pierwszą wolną nazwę z `Texte.dat [STAEDTE]` i kolejny numer wśród miast gracza.
Pozycja to pierwsze pole kontoru. Kontoru nie można zburzyć.

### Rozbudowa kontoru

Kliknij własny kontor i wybierz rozbudowę o jeden poziom. Próg mieszkańców dla nowego
poziomu może spełnić dowolne własne miasto. Kontor zachowuje pozycję, obrót i numer magazynu,
a miasto zachowuje terytorium, ustawienia handlu i pozostałe zapasy. Statki nadal korzystają
z tego samego miejsca przeładunku. Wyższe poziomy można też wybrać w menu budowy jako osobne
budynki. [Poradnik, poziomy kontorów](https://timhowgego.wordpress.com/anno_1503/gameplay/roads_storage/)

Reguła rozbudowy w a1503 to dopłata dodatniej różnicy kosztów z `Anlagen.dat` za złoto i każdy
materiał osobno. Poziom II kosztuje 150 złota. Poziom III kosztuje kolejne 300 złota, 5 t narzędzi
i 12 t cegieł. Materiały pobiera magazyn miasta rozbudowywanego kontoru.

### Rozszerzanie terytorium

Rynek główny stawiamy na terenie własnego miasta. Podgląd pokazuje wolne pola, które przyłączy,
a po budowie granica i obszar dostępny pod kolejne budynki od razu się aktualizują. Cudze pola
zostają przy swoim właścicielu. a1503 przyjmuje promień równy zasięgowi z danych budynku
powiększonemu o jedno pole, czyli 25 pól od środka rynku głównego I.
[Instrukcja gry, s. 26](https://www.mogelpower.de/manuals/Anno_1503_Manual.pdf#page=26)

Rozbiórka nowego rynku zwalnia pola, których nie obejmują już inne nowe rynki ani pierwotna granica
miasta. Gra blokuje rozbiórkę, jeśli istniejący budynek utraciłby w ten sposób część terytorium pod
swoim obrysem. Granice zapisane w scenariuszu pozostają podstawą terytorium.

### Statki

Reguły są nasze, bo gra ich w plikach nie opisuje:
- **Woda:** każde pole świata poza wyspami, każde pole wyspy niższe niż `HEIGHT` 16 i pole niższe
  niż 48 z teksturą wody. Plaże leżą na wysokości 16–47 tak samo jak płycizny, więc rozstrzyga
  tekstura: za wodę uznaję tekstury, których pola na wszystkich wyspach instalacji leżą głównie na
  wysokości 0–8 (0, 22–24, 26, 29, 32, 33, 36–40, 42, 52–62, 70, 100, 101, 114). Piasek plaż, także
  szarych plaż polarnych (97–99), jest lądem. Statek stojący na plaży może odpłynąć do wody oddalonej
  najwyżej o 2 pola.
- **Trasa:** najkrótsza droga po polach wody (A*, 8 sąsiadów, bez ścinania rogów lądu),
  wyprostowana tam, gdzie woda pozwala. Cel na lądzie zamienia się na najbliższą wodę (do 12 pól).
  Szukanie obejmuje prostokąt startu i celu poszerzony o 96 pól. Wybrany statek pokazuje pozostałą
  trasę na wodzie i zaznacza cel rombem. Linia przesuwa się razem ze statkiem i zatrzymuje się na pauzie.
- **Ruch:** 2 pola na sekundę czasu gry w zapisach do wersji 25, a od wersji 26 prędkość
  według typu i ładunku (`ship_speed`), w każdym kroku ekonomii (czyli także przy wczytywaniu
  zapisu). Między sekundami statek jest rysowany pośrodku drogi, więc płynie płynnie.
- **Kierunek:** statki mają 16 obrazków na kierunek. Obejrzałem je: kierunek 2 płynie w prawo
  ekranu, 6 w dół, 10 w lewo, 14 w górę, co 22,5° zgodnie ze wskazówkami zegara. W ruchu używam
  obrazków akcji 4 („Fahren”), na kotwicy akcji 0 („Stehen”).
- **Zapis gry:** rozkaz to linia `sail <statek> <x> <y>` (numer w liście jednostek scenariusza, pole
  świata).
- **Ładownie:** `WAREN` statku ma po 8 bajtów na ładownię, także pustą. Liczba ładowni jest taka sama
  dla każdego typu statku we wszystkich 55 scenariuszach (figury 1504: 2, 1506: 3, 1501/1502/1508/1509:
  4, 1505: 6, 1503/1507: 8). Pełna ładownia ma w scenariuszach najwyżej 50 t, więc tyle mieści.
- **Załadunek** (nasze reguły): statek gracza stojący najwyżej 8 pól od kontoru (`KONTOR`) jednego z
  miast gracza handluje z jego magazynem. W zakładce **Cargo** wybierz towar do wyładowania.
  Zakładka **Warehouse** pokazuje towary dostępne do załadunku. Obie listy przewijają się kółkiem
  lub strzałkami pod listą. Wybór towaru lewym przyciskiem przenosi do 10 t, prawym do 50 t.
  Ctrl przenosi 1 t, Shift przenosi maksymalną ilość mieszczącą się w statku.
  Towar idzie najpierw do ładowni z tym samym towarem, potem
  do pustych. W zapisie gry to linie `load <statek> <towar> <t>` i `unload <statek> <towar> <t>`.
- **Szlak handlowy.** Wybierz własny statek i otwórz **Trade route**. Ustaw miasto załadunku, miasto
  rozładunku, towar i limit od 1 t do pojemności statku. W dziennikach do wersji 21 górny
  limit wynosi 50 t. Strzałki i kółko zmieniają ilość o 10 t, Ctrl o 1 t, Shift o 50 t.
  **Start route** wyznacza miejsca postoju na wodzie w zasięgu własnych kontorów i sprawdza oba
  odcinki. Statek płynie do miasta załadunku, zabiera tyle, na ile pozwalają zapasy i ładownie,
  wyładowuje dostawę w drugim mieście i wraca. Od wersji 24 pusty magazyn lub brak miejsca
  powodują pominięcie załadunku i dalszy obieg. Po trzech kolejnych pominięciach pojawia się alert !;
  dodatni załadunek zeruje licznik. W zapisach do wersji 23 statek nadal czeka u źródła.
  Niedostępny kontor wstrzymuje automat przy wyznaczonym miejscu postoju.
  **Pause route** zachowuje automat, zatrzymując statek przy następnym punkcie kursu; **Resume route**
  przywraca pozostały odcinek. **Delete route** i ręczny rozkaz rejsu usuwają automat,
  pozostawiając towary na pokładzie. Starszy **Stop route** zachowuje swoje działanie anulowania.
- **Szlak wieloportowy** (wersja 25). **Trade route** otwiera plan z dwoma przystankami.
  **Add stop** wstawia przystanek za bieżącym, **Remove stop** go usuwa. Wybierz **Port**, **Action**
  (Load 1–2, Unload 1–2), pozycję **Goods**, **Ware** (`none` usuwa towar) i **Maximum per visit**.
  Strzałki, kółko i modyfikatory Ctrl i Shift działają jak w edytorze dwóch portów.
  Kliknięcie własnego kontoru na mapie wybiera port bieżącego przystanku. Pod przyciskami widać
  bieżący zapas towaru w porcie, a przy załadunku też miejsce w statku i ilość do załadowania.
  Opis dwóch portów powyżej oraz Source stock, Destination stock, Swap ports, Stock, Room
  i Loadable poniżej dotyczy gier z reguł do wersji 24.
- **Stocznia** (wersja 27, `shipyards.hpp`). Postaw stocznię z zakładki budynków nadbrzeżnych i kliknij
  ją w trybie Info. Panel podaje cenę, towary, ładownie, czas i utrzymanie każdego typu albo to,
  czego brakuje. Wybierz typ i naciśnij **Build ship**, aby zlecić budowę. **Cancel order (full refund)**
  anuluje trwające zlecenie. Towary pochodzą
  z magazynu miasta stoczni; kontor nie musi leżeć w jej zasięgu. Dane obiektu dużej stoczni podają
  tylko poziom mieszkańców, więc sama budowa stoczni nie wymaga u nas badania.
- **Nazwa i ładunek za burtę** (wersja 27). Kliknij nazwę na panelu własnego statku, wpisz nową
  (do 48 bajtów, bez `#`) i naciśnij Enter; Esc lub kliknięcie obok anuluje. **Overboard** działa,
  gdy statek nie ma szlaku, i wymaga drugiego kliknięcia.
- **Sprawdzone na grze:** w `Single_01` statek Jana płynie do najbliższego wolnego brzegu (106 miejsc
  w promieniu 250 pól), zakłada tam miasto, płacąc z ładowni i wyładowując resztę, a potem ładuje i
  wyładowuje drewno, a w nowym mieście staje dom pionierów (test na oryginalnych danych).

Panel stoczni rozdziela wybór typu od zlecenia. Lewo/prawo, Page Up/Page Down oraz kółko nad
przyciskami typów przełączają wybór; Home/End wybierają pierwszy i ostatni. Enter działa jak
Build ship, a podczas budowy nie anuluje zlecenia. Tabela Need / Stock pokazuje wymagane i posiadane
ilości, a podczas budowy Paid / Stock — zapłacone i bieżące. Kliknięcie materiału otwiera magazyn
miasta. Research otwiera lokalną instytucję na właściwej stronie badań. Back to city lub Escape
wracają do miasta, Locate yard centruje stocznię. Budowa i anulowanie mają różne przyciski.

W panelu Player → Fleet filtr Attention pokazuje szlaki wymagające uwagi, w tym trzy nieudane
załadunki. W starszych zapisach obejmuje też czekanie na zapas towaru. Paused pokazuje szlaki
wstrzymane i żądania pauzy. Order przełącza nazwę, ilość ładunku, ETA i stan. Zaznaczenie zachowuje
identyfikator statku przy zmianie kolejności. Enter otwiera ładunek, spacja i prawy przycisk wiersza
otwierają edytor szlaku. Nawigacja nie zatrzymuje automatu.

W edytorze Source stock i Destination stock prowadzą do wskazanego towaru w odpowiednim mieście.
Swap ports dotyczy tylko projektu. Lewo/prawo zmienia wiersz pod kursorem, a Enter uruchamia
projekt jednokrotnie. Przyciski Pause route / Resume route sterują wersją 24;
Delete route usuwa automat i pozostawia projekt do ponownej edycji. Sama pauza nie otwiera edycji
ustawień działającego szlaku. W starszych wersjach pozostaje Stop route.
Escape wraca do ładunku. Wartości Stock, Room i Loadable opisują bieżący stan; Loadable to minimum
limitu rejsu, aktualnego zapasu źródła i miejsca w pasujących lub pustych ładowniach.
To nie prognoza zapasów po dopłynięciu. ETA dotyczy pozostałego bieżącego odcinka,
liczonego z trasy i prędkości statku z bieżącym ładunkiem (do wersji 25 stałe 2 pola/s) w sekundach gry, bez czasu oczekiwania na towar.

Przecinek i kropka wybierają poprzedni lub następny własny statek. Odwrotny ukośnik centruje
kamerę na wybranym własnym statku. Kliknięcie nazwy portu w edytorze trasy pokazuje port.

### Burzenie i zapis gry

**Burzenie** (klawisz X albo `--build -1`): znika budynek lub pole drogi miasta gracza-człowieka
pod myszą, ze wszystkimi swoimi rekordami w `PROD2`. Sąsiednie pola dróg dostają nowe elementy
według tabeli. Burzenie nie zwraca materiałów. a1503 chroni kontory przed rozbiórką.
[Poradnik, rozbiórka](https://anno-capsu.netlify.app/1503/colony_development.html)

**Zapis gry** nie kopiuje świata, tylko podaje scenariusz i listę akcji gracza w kolejności. Wczytanie
otwiera scenariusz od nowa i wykonuje akcje jeszcze raz według tych samych reguł, więc złoto,
magazyn i elementy dróg wychodzą takie same. Plik jest tekstowy, jedna akcja na wiersz:

```text
a1503-save 27
scenario Languages/Eng/Scenes/0201SingleAddOn/single39.sze
build <wyspa> <id obiektu> <x> <y> <obrót>
found <wyspa> <id kontoru> <x> <y> <obrót>
market <wyspa> <id rynku> <x> <y> <obrót>
demolish <wyspa> <x> <y>
clear_area <wyspa> <x0> <y0> <x1> <y1>
production <wyspa> <id obiektu> <x> <y> <pauza 0/1> <pierwszy produkt 0/1> <drugi produkt 0/1>
ship_trade <statek> <miasto załadunku> <miasto rozładunku> <towar> <maks. t>
ship_plan <statek> <przystanki> {<miasto> <towary> {<akcja 0–3> <towar> <t>}}
stop_ship_trade <statek>
pause_ship_trade <statek>
resume_ship_trade <statek>
build_ship <wyspa> <x stoczni> <y stoczni> <id postaci>
cancel_ship <wyspa> <x stoczni> <y stoczni>
jettison <statek>
rename_ship <statek> <nazwa>
wait <sekundy>
research_stone_bridge <miasto>
research_weaving_mill <miasto>
research_large_ore_mine <miasto>
research_well <miasto>
research_deep_well <miasto>
research_fire_brigade <miasto>
research_library <miasto>
research_doctor <miasto>
research_faster_healing <miasto>
research_medium_trader <miasto>
research_large_trader <miasto>
upgrade_warehouse <wyspa> <nowe id kontoru> <x> <y>
```

Wyspy są numerowane w kolejności, w jakiej tworzy je przeglądarka scenariuszy: najpierw wbudowane,
potem wylosowane. F5 zapisuje do katalogu profilu, przy uruchomieniu z pakietu `.app` domyślnie
`~/Library/Application Support/a1503/saves/<scenariusz>.a1503save`
(albo do pliku z `--save`), F9 wczytuje ten plik. Z `--save` lub po `--load` gra zapisuje się też
po każdej akcji. Wiersz `wait` zapisuje czas gry, który upłynął przed następną akcją, więc
wczytanie odtwarza też produkcję i koszty.

Nowe zapisy scalają sąsiednie wiersze `wait` i pomijają oczekiwania długości zero. Zapis
zachowuje czas gry i kolejność pozostałych akcji. Polecenie `save --compact` wypisuje wynik na
standardowe wyjście. Użyj innego pliku jako celu przekierowania. Polecenie `save` sprawdza składnię
i podaje wersję, scenariusz, czas oraz liczbę akcji. Opcja `--timeline` podaje czas gry lub przedział
czasu obok każdej akcji.

W grze otwórz **Options → Saved games**, aby zobaczyć scenariusz, czas rozgrywki i wersję zapisu.
Lista pokazuje najnowsze pliki na górze. Przewijaj ją kółkiem lub przyciskami u dołu, albo
wybierz zapis klawiszami strzałek i PgUp/PgDn. **Load selected** lub Enter wczytuje zaznaczony plik.
**New save** zapisuje grę pod własną nazwą w folderze `saves/manual`. Wpisz nazwę i naciśnij Enter
lub **Save**. Esc anuluje wpisywanie i wraca z listy do Opcji. Pliki z błędami lub brakującym
scenariuszem są opisane na liście. F5 i F9 nadal obsługują szybki zapis i wczytanie.

Wersja 27 jest domyślna dla nowej gry. Dodaje stocznie, utrzymanie statków, dwa badania oraz wiersze
`build_ship`, `cancel_ship`, `jettison` i `rename_ship`; starsze wersje je odrzucają. Nazwa to reszta
wiersza do znaku `#`. Zbudowany statek dostaje kolejny numer na liście jednostek, więc dalsze akcje
mogą się do niego odwoływać. Zapisu z `build_ship` nie da się wczytać bez typu statku z `Figuren.dat`.

Wersja 26 uwzględnia typ i ładunek statku w jego prędkości.

Wersja 25 odtwarza szlaki wieloportowe z wiersza `ship_plan`:
po liczbie przystanków każdy podaje miasto, liczbę towarów i dla każdego towaru akcję
(0 i 1 ładują, 2 i 3 wyładowują), numer towaru i ilość. Starsze wersje odrzucają ten wiersz.

Wersja 24 odtwarza pominięte załadunki, liczniki ostrzeżeń,
żądania pauzy, postoje i wznowienia szlaków. `pause_ship_trade` oraz `resume_ship_trade` wymagają
wersji 24. Wersje do 23 czekają przy pustym źródle i nie zmieniają znaczenia historycznych akcji.
Punkty są obecnie punktami łamanej wyznaczonej przez a1503, bez edycji boi opisanej w lokalnej pomocy.

Wersja 23 uwzględnia przydatność klimatyczną upraw, a wersja 22 większe ilości na rejs
zgodnie z liczbą ładowni. Starsze dzienniki zachowują poprzednie reguły tych mechanizmów.

Wersja 21 odtwarza budowę pozostałych kopalń i kamieniołomów według reguł stanowiska.
Starsze zapisy zachowują dotychczasowe zasady budowy tych obiektów.

Wersja 20 odtwarza stan płytkich zapasów rudy na przypisanych stanowiskach.
Wersje do 19 zachowują poprzednie zasady wydobycia.

Wersja 19 odtwarza zachorowania, leczenie i badania medyczne na podstawie akcji gracza i czasu gry.

Wersja 18 sprawdza dojście z domu do straganu, karczmy lub usługi. Wersja 17 i starsze nadal
liczą dostępność według zasięgu. Połączenia piesze są wyliczane z odtworzonej mapy.

Wersja 17 kieruje wozy, tragarzy i straż przez dojścia wyznaczone z danych budynków.
Starsze zapisy odtwarzają trasy według obwodu budynku.
Wersja 16 włącza pożary oraz gaszenie. Wiersze `wait` wraz z akcjami budowy i rozbiórki odtwarzają
siłę pożaru, stan domów oraz położenie i pracę strażaków. Starsze zapisy zachowują swoje reguły.
Wersja 15 uruchamia badania cywilne i produkcję zależną od żyzności. Akcja `build` z ID głębokiej
studni może zastąpić zwykłą studnię. Wczytanie odtwarza też zmianę limitu wiedzy po budowie lub
rozbiórce biblioteki.
Wersja 14 odtwarza budowę kopalni rudy na stoku i rozbudowę. Wiersz `build` z ID dużej
kopalni zastępuje małą o tej samej kotwicy i obrocie. Wersje do 13 zachowują dotychczasowe
reguły umiejscowienia i obsadzenia pola.
Wersja 13 włącza badanie dużej kopalni rudy i wymóg jego ukończenia przed budową.
Wersja 12 włącza badanie tkalni i wymóg jego ukończenia przed budową. Wersja 11 włącza sterowanie produkcją. Wersja 10 włącza wypas i podwójną
produkcję małych gospodarstw.
Wersja 9 włącza zbiory, wycinkę i odrastanie roślin. Wersja 8 włącza kursy
tragarzy i osobne zapasy alkoholu w karczmach.
Wersja 7 włącza dojrzewanie pól, wydajność zależną od liczby upraw i natychmiastowe
zaopatrzenie karczm. Wersja 6 włącza czas przejazdu wozów. Wersja 5 wymaga ciągłej drogi
do odbioru towarów przez rynek lub kontor i przekazuje je od razu po odbiorze.
Wersja 4 odtwarza wymagania dotyczące pól i drzew. Wersja 3 odtwarza sprzedaż
mieszkańcom według dotychczasowych zasad. Wersja 2 odtwarza zasięg zaopatrzenia,
lokalne zapasy i poprzedni model dochodów. Wersja 1 odtwarza także produkcję bezpośrednio przez
wspólny magazyn miasta.
Wiersz `found` odtwarza założenie miasta z ładunku statku. Starsze zapisy z wierszem `build`
dla pierwszego kontoru odtwarzają poprzednią kolejność finansowania: najpierw sprawdzają magazyny
istniejących miast, potem ładownie pobliskich statków.
Wiersz `market` odtwarza budowę rynku wraz z przyłączeniem pól. Wiersze `build` ze starszych
zapisów nadal odtwarzają budowę rynku według reguł sprzed rozszerzania terytorium.
Wiersze `research_…` zapisują rozpoczęcie konkretnego badania w wybranym mieście.
Wiersze `wait` odtwarzają naliczanie wiedzy i postęp badania.
Wiersz `upgrade_warehouse` odtwarza rozbudowę istniejącego kontoru o jeden poziom.
Wiersze `ship_trade`, `stop_ship_trade` i `wait` odtwarzają ustawienia szlaku, jego przebieg
i ładunek w drodze. Szlaki korzystają z reguł gospodarki zapisanych w nagłówku gry.

### Czas gry i produkcja

**Dane** są w `Anlagen.dat`. Sprawdziłem je z opublikowanymi danymi budynków gry: zgadzają się dla
wszystkich ośmiu porównanych budynków.

| Chunk | Znaczenie |
|---|---|
| `PROD3` `u16` pod 0 i 2 | utrzymanie przy przestoju i przy pracy (złoto, zakładam, że na minutę) |
| `PROD3` `float` pod 8 | sekundy pracy na tonę towaru |
| `WARE` (pierwszy) | produkowany towar (u straganów: sprzedawany) |
| `ROHSTOFF` (pierwszy) | surowiec: towar (np. `WOLLE`) albo roślina, zwierzę, złoże (`GETREIDE`, `FISCH`) |

Przykłady:

| Budynek | Sekundy na tonę | Utrzymanie (praca / przestój) |
|---|---|---|
| chata rybaka | 15 | 20 / 12 |
| farma zboża | 7 | 10 / 5 |
| plantacja przypraw | 40 | 40 / 20 |
| tkacz | 43 | 15 / 10 |
| powroźnik | 50 | 16 / 6 |

**Reguły** są na razie nasze (`engine/assets` `economy.*`):
- **Krok:** czas płynie krokami po jednej sekundzie gry przy zwykłej szybkości.
- **Produkcja:** budynek produkcyjny odkłada tonę towaru do lokalnego zapasu po każdym cyklu
  produkcji. Panel budynku pokazuje ten zapas. Producent musi stać w zasięgu rynku
  lub kontoru, a krawędzie obu budynków musi łączyć ciągła droga. Sieć łączy polne i brukowane
  odcinki bokami oraz prowadzi przez mosty wzdłuż ich osi.
- **Wozy:** rynek główny i kontor obsługują po jednym wozie. Czas kursu liczy się po najkrótszej
  drodze w obie strony, z prędkością jednego pola na sekundę. Po kursie do magazynu trafiają
  maksymalnie cztery tony z zapasu producenta. Gdy połączenie zniknie podczas kursu, towar
  czeka u producenta na następny kurs. W widoku izometrycznym widać animowany wóz jadący
  po drodze. Gdy może skorzystać z objazdu, widok pokazuje nową trasę z dotychczasowym terminem dostawy.
- **Przetwórnie:** warsztat pobiera tonę surowca od producenta w swoim zasięgu. Gdy jej tam
  brakuje, może sięgnąć do magazynu przez rynek główny lub kontor w swoim zasięgu. Dostawy
  odbywają się między budynkami tego samego miasta. Bezpośredni odbiór surowca przez warsztat
  nadal opiera się na zasięgu. Wozy, tragarze i załogi straży od wersji 17 uwzględniają dojścia
  wyznaczone z danych budynków.
  [Poradnik, zasięg i przewóz towarów](https://timhowgego.wordpress.com/anno_1503/started/)
- **Pola i drzewa:** farma potrzebuje dojrzałego pola właściwej uprawy w zasięgu i na terytorium
  miasta. Pola przechodzą stadia wzrostu przez czas zapisany w `Anlagen.dat`. Każde dojrzałe pole
  zwiększa tempo pracy farmy o równy udział, aż do pełnej wydajności przy limicie danej uprawy
  (np. 22 pola zboża). To liniowe przybliżenie oparte na tabeli efektywnej liczby pól. Drwal
  potrzebuje przynajmniej jednego dojrzałego drzewa w zasięgu na swojej wyspie. Bez zasobu cykl
  produkcji stoi, a budynek płaci za przestój. Panel pola pokazuje wzrost, panel farmy wydajność,
  a panel drwala liczbę dojrzałych drzew w zasięgu.
  [Tabela wydajności upraw](https://anno-capsu.netlify.app/1503/production_efficiency.html)
- **Zbiory i wycinka:** w uproszczonym cyklu pole odrasta po oddaniu 3 ton produktu, pole trzciny
  cukrowej po 1 tonie, a drzewo po wyprodukowaniu 1 tony drewna. Dojrzałe rośliny w zasięgu
  kilku budynków są wspólnym zasobem. Wzrost korzysta z czasu wpisanego w `Anlagen.dat`.
  Jeśli budowa usunie odrastające drzewo, nie odrośnie ono pod budynkiem.
- **Wypas i małe gospodarstwa:** farmy owiec i bydła wykorzystują wolną trawę na płaskich polach
  w zasięgu, na terytorium miasta. Drogi, drzewa, uprawy i budynki zajmują te pola. Małe gospodarstwo
  produkuje żywność z pastwiska i alkohol z ziemniaków. Każdy produkt ma osobne tempo, lokalny zapas
  i odbiór przez wozy. Panel pokazuje oba zapasy. Las zasiany ręcznie dorasta i może zaopatrywać
  drwala. [Instrukcja gry, s. 29](https://www.mogelpower.de/manuals/Anno_1503_Manual.pdf#page=27)
- **Sterowanie produkcją:** kliknij własny zakład i użyj **Pause production** albo **Resume production**.
  Wstrzymany zakład zatrzymuje cykl i płaci stawkę przestoju. Wozy i inne zakłady mogą odebrać
  istniejący zapas. Małe gospodarstwo ma osobne przełączniki żywności i alkoholu. Po wyłączeniu
  jednej gałęzi druga przejmuje jej nominalne tempo, nadal zależne od dostępnych surowców.
  [Instrukcja gry, s. 28–29](https://www.mogelpower.de/manuals/Anno_1503_Manual.pdf#page=26)
- **Utrzymanie:** każdy budynek kosztuje 1/60 swojego utrzymania na sekundę, przy pracy albo przy
  przestoju. Gracz płaci całymi monetami, w miarę jak się zbierają.
- **Kto żyje:** tylko miasta gracza-człowieka. Gracze komputerowi stoją w miejscu.

W teście starszych reguł `single39` przez 10 minut cztery farmy lnu dają 80 ton lnu, a utrzymanie
miasta kosztuje 920 złota.
W `Single_01` kontor (15 złota na minutę) i chata drwala (12) kosztują 27 złota na minutę, a chata
dokłada tonę drewna co 18 sekund.
`--play-seconds N` przewija czas gry od razu (600 sekund w kilka milisekund).

### Mieszkańcy i sprzedaż

**`Menge` to tony na 100 mieszkańców na minutę.** Tak wychodzą opublikowane liczby, ilu mieszkańców
zaopatruje jeden budynek: saliny (6 t/min) 3000 pionierów (`Menge` soli 0,2), manufaktura tytoniu
(2 t/min) 500 osadników (0,4), tkalnia (1,4 t/min) 349 pionierów (0,4), garbarnia (1,67 t/min) 417
pionierów (0,4), piekarnia (6 t/min) 667 osadników (0,9). Rybak i myśliwy według tych liczb
wyżywiają mniej więcej pięć razy mniej osób, niż wynikałoby z ich sekund na tonę (15 i 6). Pewnie
ich czas nie obejmuje drogi do łowiska, więc u nas łowią na razie za szybko.

**Reguły** (`economy.*`; jak gra łączy tabele, nie wiadomo, więc to nasze reguły):
- **Domy:** dom klasy (jego `PRODTYPE`) mieści `Wohnmax` mieszkańców. Domy scenariusza są pełne
  na starcie, nowo zbudowane mają jednego mieszkańca.
- **Sprzedaż:** każdy dom nalicza popyt według `Menge`. Zakupy odbywają się całymi tonami ze
  wspólnego magazynu miasta, jeśli odpowiedni stragan jest w zasięgu domu. Stragan sprzedaje oba
  towary wymienione w `WARE`, np. żywność i sól. Domy kupują alkohol z osobnego zapasu karczmy.
- **Dojście:** od wersji zapisu 18 potrzebne są jednocześnie placówka w zasięgu domu i ciągłe
  przejście między ich wejściami. Drogi, dostępny ląd i mosty tworzą połączenia. Zabudowa i woda
  mogą je przerwać, a most łączy brzegi tylko w osi przęsła. Dla obiektu bez danych wejścia
  sprawdzane są pola wzdłuż obwodu. Odległość jest mierzona między budynkami, a otwarte dojście
  może prowadzić okrężnie. [Poradnik o zasięgu usług](https://anno-capsu.netlify.app/1503/colony_development.html)
- **Dostawy do karczm:** tragarz chodzi po dostępnym lądzie i mostach, omijając budynki. Wybiera
  producenta alkoholu w zasięgu karczmy, a gdy nie ma dostępnego producenta z zapasem, idzie do
  rynku lub kontoru w zasięgu. Pobiera do 2 ton i dodaje je do zapasu karczmy po powrocie.
  Karczma zleca kolejny kurs, gdy ma najwyżej 2 tony. Po zablokowaniu drogi powrotnej tragarz
  szuka objazdu lub czeka z ładunkiem na otwarcie przejścia. Widać go na mapie izometrycznej,
  a panel karczmy pokazuje zapas i przewidywany czas powrotu. Od wersji zapisu 17 tragarz wybiera
  dojścia z danych budynku. [Poradnik o straganach i karczmach](https://anno-capsu.netlify.app/1503/colony_buildings)
- **Nastrój:** dla każdej potrzeby liczy się udział popytu zaspokojonego przez pobliskie stragany i
  karczmy albo dostępność odpowiedniego budynku w zasięgu domu. `THEATER` to `BADEHAUS`, a
  `PARK` to `PAVILLION` albo `ZIERDE`. Do nastroju liczą się potrzeby z `Force: TRUE`.
  Udział zaspokojenia potrzeby w 21 krokach
  (co 5%) wybiera wartość z `NahrungTab` dla żywności, `BedarfTab` dla średniej pozostałych
  towarów i `InfraTab` dla budynków. Nastrój klasy to najgorsza z trzech wartości (od −2 do 2).
- **Przyrost:** `VermehrTab[nastrój + 2]` mieszkańców na minutę wprowadza się do domu albo z niego
  wyprowadza (pionierzy od −0,25 do +0,5, pusty dom zapełnia się więc w około 16 minut).
- **Dochody:** za każdą sprzedaną tonę gracz dostaje cenę bazową `Preis` i sumę pasujących premii
  klimatycznych `Bonus` z `BGruppen.dat`. Wybór poziomu `PreisLevel` wymaga porównania ze sprzedażą
  w oryginalnej instalacji. Panel miasta i bilans gracza pokazują sprzedaż z ostatnich 60 sekund gry. Starsze zapisy w wersji 1 i 2
  odtwarzają dotychczasowe podatki. [Poradnik o cenach](https://anno-capsu.netlify.app/1503/colony_development.html) · [Poradnik o dochodach](https://timhowgego.wordpress.com/anno_1503/started/)

W **Overview** miasta widać mieszkańców każdej klasy, liczbę domów, nastrój i braki.
Po wybraniu własnego domu przycisk **Household needs** pokazuje zajętość, nastrój, następną klasę
i warunki awansu, w tym brakujące materiały. Kolumna **City** podaje procent zaspokojenia
potrzeby używany przez symulację dla całego miasta. Kolumna **Access** odnosi się do konkretnego domu.
Pokazuje brak placówki (**No site**), placówkę poza zasięgiem (**Too far**), zablokowane dojście
(**Blocked**) albo otwarte dojście (**Open**). Dostępność towaru zależy też od zapasu. W starszych
zapisach kolumna **Local** pokazuje zasięg usług. Gwiazdka oznacza potrzebę liczoną przy awansie.

Bilans gracza pokazuje stan skarbca, stawkę utrzymania i faktyczne przepływy z ostatnich 60 sekund
gry (lub odkąd gra ruszyła). Wynik operacyjny uwzględnia dochód mieszkańców i pobrane utrzymanie.
Przepływ uwzględnia również zakupy i sprzedaż u kupca. Budowa i badania są opłacane osobno.

### Awans domów

**Dane:** kolejność klas i potrzeby potrzebne tylko do awansu (`Force: FALSE`) są w `BGruppen.dat`.
Kupcy mają `NoUpgrade` (arystokratów się buduje), a pionierzy `NoDowngrade`. Wszystkie domy mają
4×4 pola. Koszt awansu pochodzi z opublikowanych danych gry: pionier → osadnik 1 narzędzie i 4
drewna, osadnik → mieszczanin 2 narzędzia, 2 drewna i 4 cegły, mieszczanin → kupiec 5 narzędzi,
5 drewna i 4 cegły. Lista identyfikatorów w `PROD3` domu to nie domy docelowe, tylko krzaki i
rośliny ogródka („BuschSued05”, „OhrenKaktus01”).

**Reguły** (nasze):
- **Warunki:** dom awansuje, gdy jest pełny, jego klasa jest co najmniej „happy”, każda potrzeba
  klasy (także ta do awansu) była zaspokojona przez co najmniej połowę ostatniej minuty, a
  magazyn miasta ma materiały.
- **Skutek:** dom zamienia się w dom następnej klasy (który z nich, zależy od pozycji),
  zachowuje mieszkańców i może urosnąć do nowej pojemności.
- **Tempo:** w każdym mieście awansuje najwyżej jeden dom na sekundę.
- **Spadek:** gdy klasa jest „furious” (nastrój −2), mieszkańcy wyprowadzają się; dom, w którym
  zostało ich nie więcej niż mieści dom klasy niższej, spada do niej (kupiec → mieszczanin →
  osadnik → pionier; pionierzy mają `NoDowngrade`). Materiały nie wracają. W każdym mieście spada
  najwyżej jeden dom na sekundę.

W kampanii 4 w ciągu 20 minut awansuje 21 domów pionierów, a w kampanii 3 pięć. Wczytanie zapisu z
20-minutowym czekaniem daje tę samą mapę co gra.

### Panel boczny

Wszystkie elementy pochodzą z `ToolGfx/Fenster.tex` (nazwy z `Fenster.inc`):
- **Zakładki** `MAINTAB` (61×63): budowa, gracz, info, opcje; najpierw cztery szare, potem cztery
  kolorowe (aktywne).
- **Deska z tytułem** `PLANKEGROSS` (241×48), a pod nią tło strony `VIEWINFOPIONIERMAIN_BK` (szkic
  miasta).
- **Kategorie budowy** `VIEWBAUTAB` (42×46): osiem par (szara, kolorowa) w kolejności zakładek menu:
  budynki publiczne, drogi, farmy, warsztaty, wybrzeże (Neptun), kopalnie, wojsko, ozdoby (tych
  jeszcze nie ma).
- **„?”** `NO_KLICK` (50×50, dwa stany) zastępuje ikonę budynku, na który żadne miasto gracza nie ma
  jeszcze mieszkańców, jak w grze. Najechanie pokazuje nazwę i wymaganie („needs 30 settlers (12 now)”).
- **Bilans gracza w starszych zapisach** `SPIELER_BILANZ_BK`: wiersze mieszkańców, podatków, utrzymania, sprzedaży,
  zakupów, wojska i salda. Ramki wierszy zmierzyłem na obrazku (góra 18, 48, 78, 108, 138, 168 i 228,
  prawa krawędź 237). Liczby są na minutę według ostatniej sekundy gry; sprzedaż i zakupy dotyczą
  ostatnich wizyt kupca, a wojsko to na razie 0.
- **Opcje:** zapis (F5), wczytanie (F9), pauza, tempo ×1/×2/×4/×8, powrót do menu.

Rama była dotąd rysowana w całkowitej wielokrotności 1024×768, więc w większym oknie zostawała mała.
Teraz skala to mniejszy ze stosunków szerokość/1024 i wysokość/768 (z wygładzaniem), czyli proporcje
są te same co w grze w 1024×768.

### Budynki odblokowywane progami mieszkańców

**Dane:** każdy budynek w `Anlagen.dat` ma `INFRAMIN` (np. `INFRA_STUFE_2A`), a sekcja
`[BAUSTUFEN]` w `BGruppen.dat` podaje dla każdego progu klasę i liczbę mieszkańców:
`Stufe: INFRA_STUFE_2A, 1, 25` to 25 osadników (klasa 1) lub wyższych. `INFRA_EVER` (0, 0) jest
dostępny zawsze.

**Reguła:** wystarczy, że jedno miasto gracza osiągnie próg mieszkańców danej lub wyższej klasy.
Odblokowany budynek można postawić na terytorium dowolnego własnego miasta, a materiały pobierane
są z magazynu miasta, w którym budujemy. Założenie miasta kontorem ma osobne reguły.
[Poradnik gry, wymagania budowy](https://anno-capsu.netlify.app/1503/colony_buildings)

Menu budowy pokazuje „?” przy zablokowanych budynkach. Podgląd i próba budowy podają próg
oraz stan pierwszego miasta gracza, np. „needs 25 settlers (12 now)”.

### Zasięg budynków

**Dane:** bajt 17 nagłówka `HEAD` obiektu w `Anlagen.dat` to obszar działania w polach od krawędzi
budynku: domy, rynki i kościół 24, kaplica i mała karczma 20, rybak 7, myśliwy 8, studnie i farmy
3–5, wielorybnik 60. To opublikowane wartości „Service Area” (np. dom 23, mała karczma 19, rybak 6,
wielorybnik 60) z dokładnością do jednego pola. W scenariuszach gry 7600 z 7953 par dom – rynek,
kaplica lub karczma jego miasta leży w zasięgu domu.

**Reguła** (nasza): potrzeba budynku (karczma, kaplica, ...) jest spełniona w takiej części, w
jakiej części domów, które jej potrzebują, budynek tego rodzaju stoi w obszarze działania domu
(pole bliżej niż zasięg od najbliższego pola domu, w linii prostej). Ta część zastępuje
dotychczasowe „jest w mieście albo nie” i jak wcześniej uśrednia się przez ostatnią minutę.
Towary nadal są wspólne dla całego miasta. Przy stawianiu budynku jego obszar działania jest
lekko podświetlony.

### Handel z kupcem

Reguły są nasze, bo gra ich w plikach nie opisuje:
- **Ustawienie.** W zakładce **Trade** wybierz towar i kliknij przycisk sprzedaży. Przycisk
  przełącza próg po kolei od wyłączonej sprzedaży przez pozostawienie 50 t i 20 t do sprzedaży
  całego zapasu. W **Stock** ten sam skrót działa po kliknięciu ikony towaru.
- **Kupiec:** co 5 minut gry wolny kupiec odwiedza każde miasto gracza z kontorem. Kupuje nadwyżkę
  ponad ilość do zostawienia, najwyżej 30 t każdego towaru, po cenie z `[WAREN]` w `BGruppen.dat`.
  Panel miasta pokazuje jego ostatnią wizytę.
- **Zakup.** Przycisk zakupu w **Trade** oraz prawy przycisk na ikonie w **Stock** przełączają
  uzupełnianie zapasu między wyłączeniem, 20 t i 50 t.
  Kupiec dowozi to, czego brakuje do tej ilości, najwyżej 30 t każdego towaru na wizytę, za 5/4
  ceny (żeby kupowanie i sprzedawanie tego samego towaru nic nie dawało), i tyle, ile złota gracza
  starczy. Towar jest albo kupowany, albo sprzedawany: jedno ustawienie wyłącza drugie.
- **Listy** obejmują także towary o zerowym stanie, które można zamówić. W cudzym mieście **Trade**
  pokazuje oferty zapisane w scenariuszu. Listy przewija się również przyciskami pod tabelą.
- **Zapis gry:** ustawienia to akcje `sell <miasto> <towar> <ile zostawić>` i `buy <miasto> <towar>
  <do ilu>` (−1: koniec), więc wczytanie gry je odtwarza.

W kampanii 7 Hypatia, sprzedając sól kamienną ponad 50 t i tkaniny ponad 20 t, dostaje przy
pierwszej wizycie 1540 złota za 50 t. Kupując olej do lamp i tkaniny jedwabne do 50 t, płaci
6420 złota za 60 t. Kupcy zjadają jednak 9 t jedwabiu na minutę, więc mimo zakupów po kwadransie
brakuje im go, a do tego wyrobów tytoniowych, przypraw i tkanin.

### Testy

Testy (`ctest`) korzystają z lokalnej kopii gry, jeśli jest dostępna. Dekodują wszystkie 1212 plików
`.tex` (5254 tekstury), wczytują wszystkie 464 pliki wysp (443 wyspy i 21 szablonów), sprawdzają na
nich reguły obrotów i to, że bajt klimatu zgadza się z folderem. Wczytują też indeks `Anlagen.dat`,
dekodują wszystkie sprite'y zoomu 2 i sprawdzają, czy każdy obiekt z wysp Nord istnieje, a w
zestawach grafik: palety, pełne obroty animacji i długość wierszy cieni. Wczytują
wszystkie 55 scenariuszy (669 wysp wbudowanych, 360 linków) i sprawdzają, czy wyspy się nie nakładają,
a ich obiekty istnieją w `Anlagen.dat`. Wczytują wszystkie 31 czcionek i sprawdzają nazwy grafik ramy ekranu oraz liczby ikon towarów w `Fenster.tex`. Sprawdzają tabele i potrzeby pięciu klas z `BGruppen.dat` (każda potrzeba to towar z ceną albo istniejący rodzaj budynku) i jednostkę `Menge` na salinie i manufakturze tytoniu. Wczytują wszystkie 368 postaci z `Figuren.dat` i sprawdzają,
czy każdy statek i żołnierz ze scenariuszy ma swoją postać i leży w świecie. Sprawdzają też miasta:
wyspę, nazwę, gracza, terytorium (bez nakładania się) oraz to, że budynki i flagi leżą w
terytoriach, a także 56 towarów z ich nazwami w `Texte.dat`, magazyny miast i ich listy budynków,
oraz to, że wszystkie 500 narożników murów zgadza się z orientacją świata. Sprawdzają reguły budowy
(budynki gry w swoich miejscach, co najmniej 90% dozwolonych), dopasowanie menu budowy, tabelę
elementów dróg na wszystkich polach dróg scenariuszy, reguły brzegu na budynkach przybrzeżnych gry
(co najmniej 85%), terytorium zakładanego miasta na miastach z jednym kontorem (co najmniej 80%) i
liczenie brakujących kosztów. Na koniec
budują w single39 farmę i drogę, burzą jej pole, odtwarzają założenie miasta na wyspie 9 według reguł
starszych zapisów, puszczają 10 minut czasu gry, zapisują grę, wczytują ją od nowa i porównują
budynki, złoto, magazyn i nowe
miasto. Test gospodarki liczy produkcję, przestój przetwórni i utrzymanie co do monety.
Test dojść sprawdza wpływ przeszkody i jej rozbiórki na sprzedaż żywności i alkoholu oraz obsługę
kaplicy, zmianę kierunku mostu i obrotu wejścia, cztery stany w panelu domu i zachowanie wersji 17.
W `Single_01` testy stawiają też rynek główny, sprawdzają przyłączenie pola lądu i jego zwolnienie
po rozbiórce.

## Struktura

| Folder | Zawartość |
|---|---|
| `engine/assets/` | odczyt plików gry: chunki, palety, tekstury, czcionki `.zei`, `.inc`, `Texte.dat`, wyspy, scenariusze, teren, `Anlagen.dat` (bez SDL) |
| `engine/app/` | gra: wyszukiwanie danych, okno SDL3, menu główne, galeria grafik, przeglądarka map (wyspy i scenariusze), kamera, warstwa obiektów, rama ekranu gry |
| `tools/a1503-tool/` | narzędzie wiersza poleceń |
| `tests/` | testy jednostkowe i testy na oryginalnych danych |

## Licencja i znaki towarowe

[GPL-3.0-or-later](../LICENSE)

*Anno* jest znakiem towarowym Ubisoft. Projekt nie jest powiązany z Ubisoft, Max Design ani Sunflowers.
