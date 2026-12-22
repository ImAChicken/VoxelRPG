# Cooking and meals

What you make at a fire, and what eating it does.

## Meals

Like Valheim's: a meal doesn't fill a hunger bar, it makes you more than you were for a while. Eating one takes one of
four food slots (the coloured squares by your health bar) and gives:

| Key in `food = { }` | What |
|---|---|
| `health` | more max health |
| `stamina` | more max stamina |
| `regen` | health back a second, for the first 15 seconds only |
| `stamina_regen` | stamina back a second, for as long as the meal lasts |
| `duration` | how long, in seconds. It fades over the last 30% |

- The same meal can't be on twice. With four on, a new one only goes down once the oldest is fading.
- **`stamina_regen` never waits.** Your own stamina stops coming back while you swing, roll or cast, and for 0.7 s after. A
  meal's carries on through all of it, so it's worth most in a long fight. It adds to resting (38 a second), it doesn't
  replace it.
- An item with `heal` instead is a snack: no slot, a little health over a few seconds.

The code is `Human::eatFood`, `tickFood` and `applyFood` (`entity/Human.h`). Those own max health and stamina while a
meal is on, so nothing else should set them then.

## The cooking pot

![The pot's menu: what each takes, what it gives, and Cook 1 or Cook all](images/cooking-pot.png)

Interact with a cooking pot (there's one by the Starter Island's bonfire and one at the Caribbean island's [Soup Pot](../world/economy-hub.md#the-soup-pot), and the hammer builds them) for its list. Each
recipe is an entry in `data/registry/recipes.toml`:

- `takes` is what goes in: an item by name, or `any` of a kind (`fish`, `vegetable`). For a kind, the cheapest you
  carry goes in first, so a rare fish isn't stewed while a sardine will do.
- `makes`, and `count` if one go makes several (the menu shows it as x10).
- `station`: `pot`, or `field` for what you make sat at a fire.

On a server the server does the cooking, from its own copy of your pack ([Multiplayer](multiplayer.md)).

## Serpent Stew

Eddie, 2026-12-21: "When the serpent dies, it should drop 20 legendary serpent meat and legendary serpent head. We will use
that in the cooking pot. To make a serpent stew. I think it should have a stamina increase and a passive stamina regen."

The [sea serpent](chain-bodies.md#what-it-leaves)'s head and all 20 of its meat make one pot: ten bowls, enough to
share. Each is +70 stamina, +24 health and 5 stamina a second for 30 minutes. The next best for stamina is Hearty Stew at +32, with none
coming back.

## Adding one

1. The item, in `items.toml`, with its `food`.
2. The recipe, in `recipes.toml`. F6 reloads both.
3. Its icon: a picture in `tools/gen_item_icons.py` (stews share the bowl, in the item's `color`), then run it.

`farm_test` cooks from a pack and eats the results; `fishing_test` covers roasting and the food slots.
