# Blackwood OS

**An operating system that behaves like a haunted country house.** You don't open apps, you walk into rooms. A murder mystery unfolds inside it in real time, whether you're watching or not.

**Device:** Kindle Paperwhite 3 (7th generation, 2015), 6-inch touch e-ink screen, 1072 x 1448, black and white.

## The house is the interface

| Room | What it does |
|---|---|
| **Entrance hall** | Home screen: a grandfather clock with the real time, and real weather through the window |
| **Library** | Your books and reader |
| **Study** | Calendar events as sealed letters, plus your case notebook |
| **Drawing room** | Where you question suspects |
| **Cellar** | Settings: Wi-Fi, brightness, battery |
| **Locked room** | Opens only when you've earned it |

**Look:** an old book engraving, with black ink, cross-hatching and candlelight. No icons and no menus.

## A case, day by day

- **Monday:** a letter arrives. Lord Blackwood is dead, and six people are in the house.
- **During the week:** suspects follow their own schedules. The maid is in the kitchen at 7 a.m., and someone is in the library at 2 a.m.
- **Any time:** write a question with your finger, and the suspect's reply appears in their handwriting. They remember what you asked, and they may lie.
- **Sunday:** you make one accusation. If you're wrong, the killer escapes and can return in a later case.

## What makes it eerie

- Candles burn down with the real battery level.
- Nearby Wi-Fi networks become neighbouring houses with lit windows.
- Clues hide in the faint traces that e-ink leaves behind.
- When it sleeps, the screen shows the house at night, and sometimes something has moved.

## How it stays fair

- The killer, motive, timeline and clues are fixed before each case starts.
- The AI only voices the suspects. It can't change the solution halfway through.
- The AI runs through the laptop. The house, clock and clues work without it.

## How it runs on the Kindle

- Amazon's Linux system and the screen, touch and Wi-Fi drivers stay.
- Amazon's home screen, store and updates are switched off, not deleted, so they remain as a spare.
- The Kindle starts straight into Blackwood.
- A secret gesture returns to the normal Kindle.
- If Blackwood keeps crashing, a watchdog program starts Amazon's home screen instead.

## Build order

1. Get developer access on the Kindle, block Amazon's updates and set up SSH.
2. Save a full copy of the system to the laptop.
3. Draw one room and make it respond to touch.
4. Add the clock, weather and moving suspects.
5. Add handwriting and AI replies.
6. Add the watchdog and crash Blackwood on purpose to test recovery.
7. Start straight into Blackwood.

## First version

One room, a working clock, one suspect who moves around, and one hidden clue.

## Still to prove on the real device

- Whether e-ink traces are strong enough to hide a readable clue.
- Whether finger handwriting can be recognised reliably.
- How quickly rooms can be redrawn without distracting flashes.
