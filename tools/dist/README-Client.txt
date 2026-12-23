VoxelRPG - the game
===================
A test build for friends. Things will break: telling us what broke is the
most useful thing you can do (see "Reporting a problem" at the end).

1. Unzip this folder anywhere (Desktop is fine). Keep the files together.
2. Double-click VoxelRPG.exe. A text window opens beside the game: leave
   it open. Everything it says is also saved in the logs folder.
   Windows may say "Windows protected your PC" the first time, because the
   game isn't signed: click "More info", then "Run anyway".

Playing alone
-------------
Choose Character -> New Character: make someone, and you start on their own
island. Its gate leads to the Caribbean island, the Vertical Slice and
friends' servers. (World Generator makes worlds of any kind.)

Playing with friends at home
----------------------------
While you play: Esc -> Open to LAN. The pause menu then shows an address.
Friends on the same network: World Generator -> Join Server, and type it.
If Windows asks about VoxelRPG-Server, allow it on private networks.
Keep VoxelRPG-Server beside VoxelRPG: it's what hosts.

Playing on a server
-------------------
World Generator -> Join Server   (Play as: your own character, or one the
                                  server keeps under the name you type)
  Address  what the host gave you, e.g. 203.0.113.5 or 203.0.113.5:27015
           (leave it empty only if the server runs on this same computer)
  Name     your character on that server. Use the same name next time to
           get your character back. Letters, digits, - and _ only.

If it says "version mismatch", you and the host have different builds:
get the newest zip from the same place the host did.
If it says "no answer", the address is wrong, the server isn't running, or
the host's router isn't letting you in (that's for the host to fix).

On a server you can walk, fight, build with the Builder's Hammer, use
tools, open chests, talk, and go through the gates together. Not on a
server yet: searching bodies.

Things to try
-------------
- The gate near the start: interact with it, open the Vertical Slice 3,
  and walk through. Follow the roads and trails past the lakes to the
  golden pole, and touch it when you're ready for a fight. It stays open
  4 hours of play. The things living along the way drop coins.
- The Caribbean island, by the same gate: shops, a bank and good fishing.
- Fishing: every lake has its own fish. Cook them at a cooking pot.
- The Builder's Hammer: tap the right mouse button to pick a piece,
  left click to place it, hold the right button on a piece to take it
  down. The menu's Palettes tab changes what walls are made of.
- Villages: talk to the villagers (E), and see who's out at night.
- Dying: you lose nothing. For 30 seconds a friend can bring you back
  with a heal (the Rekindle spellbook); then pick where to come back:
  the last portal you came through, the last bonfire you rested at
  (hold E by it) or the last bed you slept in, even in another world.

Keys
----
W A S D  move          Space  jump        Ctrl  crouch
Shift    hold: sprint, tap: roll          F     grab a ledge, again to climb
Mouse    look          Left   attack / use      Right  second action
R        draw / put away weapon           X     swap weapon set
Q        hold: guard, tap as a hit lands: parry
Tab      lock on       E      interact    I     inventory
1 2      off-hand slots    3-0 / wheel  hotbar
In combat: 1 2 3 use your abilities, 4 5 6 the next one in each
           slot, hold Alt and press 1-8 for quick spells
F5       camera        F2     screenshot  Esc   menu
Change them in Esc -> Controls.

Controller
----------
Any Xbox / PlayStation / Switch style pad. Buttons are named by where they
sit (the game shows pictures), so A is the bottom face button on any pad.
Always:       Left stick move      Right stick look     A  jump
              LB  hold: sprint, tap: roll                L3 crouch
              R3  lock on          Select  draw / put away weapon
              Select + Start   inventory and the menu (Save, Settings, Quit ...)
              Hold Start   quick spells (D-pad / face buttons); Start + LB: interact
Out of combat: LT / RT  use / break
              D-pad left / right  hotbar, up  left hand
              X  the tool's option (turn the hammer's piece)
              With the hammer: B cancels, hold Y and use the D-pad to move
              the piece (RB / B up and down)
In combat:    RB light  RT heavy  LT guard / off hand
              X Y B  abilities   D-pad  next ability, down: next weapon set
In menus: D-pad / stick moves, A picks (hold A and move to drag), B goes back.
The bottom right of the screen shows what each button does right now
(Settings -> Control hints turns that off). Typing (world and server names)
needs the keyboard. Change buttons in the menu -> Controls -> Controller.

Slow computer?
--------------
Esc -> Settings: lower the chunk and render distance, set Render scale to
Auto or 70%, and turn off the shader options (roofs, glass, plants, water,
terrain shadows) to see if one of them is the problem.

Known problems (no need to report these)
----------------------------------------
- Turning the camera fast near a gate on a server can show flickering
  bits of the world for a moment.

Reporting a problem
-------------------
Send the host (or whoever gave you the game):
- what you were doing, and what happened instead
- a screenshot if it's something you can see: press F2 in game, it's
  saved in the screenshots folder next to the game
- logs\game.txt from the game's folder (logs\game-previous.txt is the
  time before, if you've started the game again since)
- if the game crashed: the logs\crash-....txt it left (a message box
  says which), and the crash-....dmp beside it if they ask for it
- version.txt, which says which build this is

Credits
-------
The people whose work is in the game, and its licences, are in
data/avatars/CREDITS.md, the LICENSE and ATTRIBUTION files beside the
things they cover in data/, art/skyboxes/License.txt, and licenses/ (the
code libraries).

Mica uses adapted artwork by SickMayo under CC BY 4.0. See data/avatars/boardwalk/ATTRIBUTION.txt for credits, source and changes.

Wardrobe artwork by milakpro, Tatenashi, Seifert and Ngakau Blake (CC BY 4.0). See data/avatars/wardrobe/ATTRIBUTION.txt for sources and changes.
