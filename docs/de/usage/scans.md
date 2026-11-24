# Scans

Das Menü **Scans** hat drei Werkzeuge für das, was aus einem Scanner kommt.

![Das Menü „Scans“ geöffnet über der Pressemappe zu Apollo 11](../../assets/screenshots/scans-menu-de-light.png#only-light)
![Das Menü „Scans“ geöffnet über der Pressemappe zu Apollo 11](../../assets/screenshots/scans-menu-de-dark.png#only-dark)

## Gerade richten und zuschneiden

Gerade richten und zuschneiden richtet schiefe Seiten aus und schneidet die dunklen Ränder des
Scanners weg. Es dreht den Inhalt der Seite und beschneidet den sichtbaren Bereich. Dadurch wird
nichts neu kodiert, und der Scan behält seine Qualität.

- Es wirkt auf die ausgewählten Seiten oder auf alle.
- Die Meldung danach nennt die geänderten Seiten und kann sie auswählen.
- Jede geänderte Seite bekommt eine Markierung, die sagt, was gemacht wurde.
- **Geraderichten und Zuschnitt entfernen** im Kontextmenü einer Seite setzt eine Seite wieder auf
  den Stand des Scans zurück.

Bei der Pressemappe zu Apollo 11, einem mit Schreibmaschine geschriebenen Dokument von 1969, richtet
es 19 von 254 Seiten aus. Bei Spinoff 1993, das in Farbe gescannt ist, sind es 45 von 146.

![Die Pressemappe nach Gerade richten und zuschneiden: eine Meldung nennt die 19 angepassten Seiten, und die Seiten 1 und 3 tragen die Markierung](../../assets/screenshots/straightened-de-light.png#only-light)
![Die Pressemappe nach Gerade richten und zuschneiden: eine Meldung nennt die 19 angepassten Seiten, und die Seiten 1 und 3 tragen die Markierung](../../assets/screenshots/straightened-de-dark.png#only-dark)

## Leere Seiten finden

Leere Seiten finden wählt die Seiten aus, auf denen so gut wie nichts zu sehen ist, etwa die leeren
Rückseiten eines beidseitigen Scans, und **Löschen** entfernt sie danach. Staub, Scannerränder und
was von der Rückseite durchscheint, zählen nicht. Es prüft die ausgewählten Seiten oder alle.

## Vorder- und Rückseiten verschränken

Verschränken bringt einen beidseitigen Scan wieder in die richtige Reihenfolge, wenn erst alle
Vorderseiten und dann alle Rückseiten gescannt wurden:

- Alle Vorderseiten scannen.
- Den Stapel umdrehen und alle Rückseiten scannen.
- Beides laden, die Vorderseiten zuerst.

Verschränken nimmt die ausgewählten oder alle Seiten, behandelt die erste Hälfte als Vorderseiten
und den Rest als Rückseiten und ordnet sie 1, 2, 3, 4, … Bevor es etwas ändert, zeigt der Dialog,
wie viele Seiten als Vorder- und wie viele als Rückseiten genommen werden.

Die Rückseiten eines umgedrehten Stapels kommen von der letzten Seite her, und genau das erwartet
Verschränken. Sind sie schon in der richtigen Reihenfolge, **Die Rückseiten wurden von der letzten
Seite her gescannt** abwählen.

Auf der [Kommandozeile](../command-line.md) heissen die drei Werkzeuge `straighten`, `remove-blank`
und `interleave`.
