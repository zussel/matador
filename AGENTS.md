# AGENTS.md

## Projektüberblick
- **Zweck:** C++17 ORM-Bibliothek mit aktuellem Fokus auf **PostgreSQL** (`libpq` / `libpqxx`) und erweiterbarer Architektur für spätere Dialekte (**SQLite, MySQL, SQL Server**).
- **Tech-Stack:** C++17 (`-std=c++17`), CMake (>= 3.20), PostgreSQL, **Catch2** (v3) für Tests.
- **Projektstruktur:**
  - `include/matador/` – Öffentliche Header-Dateien (API-Stabilität & saubere Trennung beachten)
  - `src/query` – Datenbank-agnostischer Kern (Entity-Mapping, Query-AST/Builder, Session/Repository)
  - `src/utils` – Allemeine Klassen
  - `src/backends/postgres` – PostgreSQL-spezifischer Treiber, SQL-Generator & Typ-Mapping
  - `tests/query/` – Schnelle Unit-Tests ohne Datenbankverbindung (SQL-Generierung, Mapping, Edge-Cases)
  - `tests/backends/tests/` – DB-unabhängige-Integrationstests
  - `tests/backends/postgres/` – Konfigurierte PostgreSQL-Integrationstests gegen eine laufende Test-DB

## Befehle (Configure, Build, Tests)
- **Konfigurieren:** `cmake -B build -S . -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON`
- **Kompilieren:** `cmake --build build -j`
- **Alle Tests ausführen:** `ctest --test-dir build --output-on-failure`
- **Nur Unit-Tests (ohne laufende DB):** `./build/Debug/bin/MatadorTests.exe -r xml -d yes --order lex`
- **Nur PostgreSQL-Integrationstests:** `./build/Debug/bin/PostgresTests.exe -r xml -d yes --order lex`
- **Einzelnen Catch2-Testfall ausführen:** `./build/Debug/bin/PostgresTests.exe -r xml -d yes --order lex "Testfall Name"`

## Architektur- & C++17-Konventionen
- **Multi-DB-Design (Wichtig!):** Trenne strikt zwischen generischem Query-Modell (`src/query/`) und dialektspezifischer SQL-Generierung (`src/backends/`).
  - Keine PostgreSQL-spezifische Syntax im Core (z. B. `$1, $2` Placeholders, `RETURNING`, `SERIAL`, `::type` Casts gehören ausschließlich in den PostgreSQL-Dialekt).
  - Abstrakte Schnittstellen (`connection_impl`, `statement_impl`) so entwerfen, dass SQLite (`?`), MySQL (`?`) und SQL Server (`@p1` / `OUTPUT INSERTED`) später ohne Breaking Changes ergänzt werden können.
- **C++17 Best Practices:**
  - Nutze `std::optional` für `NULL`-fähige Spalten, `std::string_view` für lesende String-Parameter und `std::variant` für gebundene Parameterwerte.
  - Striktes RAII für Connections, Prepared Statements und Transaktionen (automatisches Rollback im Destruktor, falls kein explizites `commit()` erfolgte).
- **SQL-Sicherheit:** Nutze ausschließlich Prepared Statements / Parameter-Binding für Werte. Identifikatoren (Tabellen-/Spaltennamen) müssen über den jeweiligen Dialekt korrekt gequotet werden (`"name"` in Postgres).
- **Compile-Times:** Halte öffentliche Header in `include/` frei von Treiber-Headern (kein `#include <libpq-fe.h>` oder `#include <pqxx/...>` in öffentlichen Headern).

## Catch2 Test-Richtlinien
- **Tags verwenden:** Markiere Tests konsistent mit `[unit]`, `[integration]` und `[postgres]`.
- **Unit-Tests zuerst:** Teste die SQL-Generierung (z. B. erwartete PostgreSQL-Queries & Parameter-Reihenfolge) primär über schnelle `[unit]`-Tests ohne DB-Roundtrip.
- **Test-Isolation:** Jeder `[integration]`-Test muss seinen eigenen Zustand aufräumen oder komplett innerhalb einer Transaktion mit anschließendem `ROLLBACK` laufen.

## Arbeitsweise & Grenzen
- **Build-Verzeichnis:** Arbeite für Builds ausschließlich in `build/`. Verändere keine generierten CMake-Dateien.
- **Definition of Done:** Der Code kompiliert warnungsfrei (`-Wall -Wextra -Wpedantic`), alle `[unit]`-Tests sind grün und (sofern PostgreSQL erreichbar ist) laufen alle `[integration]`-Tests ohne Fehler durch.
- **Abhängigkeiten:** Füge keine neuen externen Bibliotheken in `CMakeLists.txt` hinzu, ohne vorher abzustimmen.
