// PlayerController.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "PlayerController.h"

auto playerActionName(PlayerAction a) -> const char* {
    switch (a) {
    case PlayerAction::UseItem:     return "use / place";
    case PlayerAction::RemoveBlock: return "remove";
    case PlayerAction::Interact:    return "interact";
    case PlayerAction::Attack:      return "attack";
    case PlayerAction::HeavyAttack: return "heavy attack";
    case PlayerAction::Guard:       return "guard";
    default:                        return "";
    }
}

auto PlayerController::readInput(Player& player, const Camera& camera,
                   float frameDt) -> void {
        const GameModeRules rules = player.rules();

        // Directions on the ground plane, from where the
        // camera is looking (pitch ignored)
        float yaw = glm::radians(camera.yaw);
        glm::vec2 forward(std::cos(yaw), std::sin(yaw));
        glm::vec2 right(-forward.y, forward.x);
        if (!seated) player.facing = glm::vec3(forward.x, 0.0f, forward.y);   // (sat: main.cpp keeps it toward the fire)

        float ahead = 0.0f, side = 0.0f;
        if (gInput.isHeld(InputAction::MoveForward))  ahead += 1.0f;
        if (gInput.isHeld(InputAction::MoveBackward)) ahead -= 1.0f;
        if (gInput.isHeld(InputAction::StrafeRight))  side  += 1.0f;
        if (gInput.isHeld(InputAction::StrafeLeft))   side  -= 1.0f;

        // the controller's left stick: a gentle tilt walks slower
        float tilt = 1.0f;
        glm::vec2 stick = gInput.padMove();
        if (glm::length(stick) > 0.0f && ahead == 0.0f && side == 0.0f) {
            ahead = stick.y; side = stick.x;
            tilt = std::clamp(glm::length(stick), 0.35f, 1.0f);
        }

        intent.move   = forward * ahead + right * side;
        // Riding an ATV (sim/Atv.h; Eddie, 2026-12-01): the stick steers
        // (sideways) and leans (forward / back), A is the gas (back + A:
        // reverse; back alone: brake), LB hops (held: load it). Keys: W
        // gas, S back (brake; with W: reverse), A / D steer, Space hops
        intent.rideSteer = 0.0f; intent.rideLean = 0.0f; intent.rideGas = false; intent.rideHop = false;
        if (player.riding && gInput.isPressed(InputAction::Crouch)) intent.rideTrick = true;   // (kept until a tick uses it)
        if (player.riding) {
            const bool onPad = gInput.padConnected();
            const auto& pn = gInput.padNow();
            float steer = 0.0f, lean = 0.0f;
            if (gInput.isHeld(InputAction::StrafeRight)) steer += 1.0f;
            if (gInput.isHeld(InputAction::StrafeLeft))  steer -= 1.0f;
            if (gInput.isHeld(InputAction::MoveBackward)) lean -= 1.0f;
            if (gInput.isHeld(InputAction::MoveForward) && lean == 0.0f) lean = 1.0f;   // (in the air: nose down)
            if (onPad && glm::length(stick) > 0.15f) { steer = stick.x; lean = stick.y; }
            intent.rideSteer = std::clamp(steer, -1.0f, 1.0f);
            intent.rideLean = std::clamp(lean, -1.0f, 1.0f);
            intent.rideGas = gInput.isHeld(InputAction::MoveForward) || (onPad && pn.down[pad::A]);
            intent.rideHop = (gInput.isHeld(InputAction::Jump) && !(onPad && pn.down[pad::A])) || (onPad && pn.down[pad::LB]);
            intent.move = glm::vec2(0.0f);
        }
        if (seated) intent.move = glm::vec2(0.0f);       // (sat resting: main.cpp stands them up)
        // L3 (crouch) is a toggle on the controller; the key is held
        bool l3 = gInput.padConnected() && gInput.padNow().down[pad::L3];
        if (l3 && !padCrouchWas) padCrouch = !padCrouch;
        padCrouchWas = l3;
        if (!gInput.padConnected()) padCrouch = false;
        intent.crouch = gInput.isHeld(InputAction::Crouch) || padCrouch;
        // Swinging an axe: a slow walk (game/AxeSwing.h)
        intent.speedScale = (player.swing.active() ? AxeSwing::MOVE_FACTOR : 1.0f) * tilt;

        // One-shots stay set until a physics tick has used
        // them (afterTick clears), so a press is never lost
        // on a frame that happens to run no tick
        if (gInput.isPressed(InputAction::Jump) && !seated)
            intent.jump = true;
        intent.jumpHeld = gInput.isHeld(InputAction::Jump) && !seated;   // (swimming: held, it keeps afloat)

        if (!seated) readRollButton(player, frameDt);

        kitGrappleHeld = false;
        readModeButtons(player, rules, frameDt);
        // a spell's button held (a charge powers up, a channel goes on:
        // game/Spells.h): any of the cast buttons, the one in use
        intent.castHeld = gInput.isHeld(InputAction::UseSlotX) || gInput.isHeld(InputAction::UseSlotY) ||
                          gInput.isHeld(InputAction::UseSlotB) || gInput.isHeld(InputAction::Block);
        if (gInput.isHeld(InputAction::QuickLayer))
            for (int i = 0; i < 8; i++) if (gInput.isHeld((InputAction)((int)InputAction::ToolbarSlot1 + i))) intent.castHeld = true;
        // the grapple: thrown from its slot (useKitItem), aimed by the
        // game (grapple::aim); held, that button swings
        intent.grappleHeld = rules.hasBody && kitGrappleHeld;

        // ── Fly mode (V) — only where the mode allows ─────
        if (!rules.canFly)
            flyMode = false;
        else if (gInput.isPressed(InputAction::ToggleFly))
            flyMode = !flyMode;

        intent.fly = flyMode;
        if (flyMode) {
            glm::vec3 camRight = glm::normalize(
                glm::cross(camera.front, camera.up));
            float lift = 0.0f;
            if (gInput.isHeld(InputAction::Jump))   lift += 1.0f;
            if (gInput.isHeld(InputAction::Crouch)) lift -= 1.0f;
            intent.flyMove = camera.front * ahead
                           + camRight     * side
                           + camera.up    * lift;
            intent.flyFast = gInput.isHeld(InputAction::Sprint);
            intent.clearOneShots();   // no jumps or rolls in flight
        }
    }

auto PlayerController::afterTick(Player& player) -> void {
        intent.clearOneShots();

        // The body just stepped up or down a ledge. Shift
        // the camera the opposite way by the same amount so
        // the view does not jump, then let it ease back.
        stepOffset     -= player.stepJolt;
        player.stepJolt = 0.0f;
        // a server correction: the same, in all three directions
        netOffset          += player.renderOffset;
        player.renderOffset = glm::vec3(0.0f);

        // Through a portal (world/PortalLinks.h): the last position
        // goes through too, so the view carries on smoothly, and the
        // game turns the camera by the portal's turn (portalTurnDeg)
        if (player.portalTrips != tripsSeen) {
            tripsSeen = player.portalTrips;
            prevPosition = glm::vec3(player.lastPortal * glm::vec4(prevPosition, 1.0f));
            glm::vec3 x = glm::mat3(player.lastPortal) * glm::vec3(1.0f, 0.0f, 0.0f);
            portalTurnDeg += glm::degrees(std::atan2(x.z, x.x));
            return;
        }
        // A teleport (respawn, popped out of the ground):
        // do not glide the camera across the gap
        if (glm::length(player.position - prevPosition) > 8.0f)
            snap(player);
    }

auto PlayerController::updateCamera(const Player& player, Camera& camera,
                      float alpha, float frameDt,
                      const IPhysics* physics) -> void {
        // Ease the step offset back to zero
        stepOffset *= std::exp(-14.0f * frameDt);
        if (std::fabs(stepOffset) < 0.01f) stepOffset = 0.0f;
        netOffset *= std::exp(-20.0f * frameDt);             // about a tenth of a second
        if (glm::length(netOffset) < 0.01f) netOffset = glm::vec3(0.0f);

        glm::vec3 pos = glm::mix(prevPosition,
                                 player.position, alpha) + netOffset;
        float eye = glm::mix(prevEye, player.eyeHeight, alpha);

        renderPosition = pos;

        // The ragdoll moves the head when the body is hit or
        // knocked down; both cameras follow it, so a shove
        // jolts the view and a knocked-down body stays in frame
        glm::vec3 eyes = pos +
            glm::vec3(0.0f, eye + stepOffset, 0.0f) +
            player.ragdoll.headOffset(alpha);

        // ── First person: camera at the eyes ──────────────
        if (!usingThirdPerson(player.rules())) {
            camera.position = eyes;
            cameraBack      = 0.0f;
            return;
        }

        // ── Third person: behind and slightly above ───────
        // The camera looks the same way as before; it just
        // backs away along its own line of sight.
        // The pivot sits a little above the head, so the
        // body is framed below the middle of the screen —
        // but never up inside a low ceiling
        float raise = THIRD_PERSON_RAISE + (player.riding ? RIDE_RAISE : 0.0f);   // (an ATV: up over it)
        if (physics) {
            RaycastResult roof = physics->raycast(
                eyes, glm::vec3(0.0f, 1.0f, 0.0f), raise);
            if (roof.hit)
                raise = std::max(0.0f, roof.distance - 0.5f);
        }
        glm::vec3 pivot = eyes + glm::vec3(0.0f, raise, 0.0f);
        float back = THIRD_PERSON_DISTANCE + (player.riding ? RIDE_BACK : 0.0f);   // (an ATV: further back)
        const float far = back;

        // Something solid between the player and the camera?
        // Pull the camera in front of it.
        if (physics) {
            RaycastResult hit = physics->raycast(
                pivot, -camera.front, far);
            if (hit.hit)
                back = std::max(THIRD_PERSON_MIN,
                                hit.distance - 1.0f);
        }

        // Ease outwards, snap inwards: a wall must never be
        // between you and the camera, even for one frame
        if (back < cameraBack) cameraBack = back;
        else cameraBack += (back - cameraBack) *
                 (1.0f - std::exp(-10.0f * frameDt));

        camera.position = pivot - camera.front * cameraBack;

        // The head under the water: the camera goes under with it, so you see the swimmer and not the water's top over
        // them (Eddie, 2026-12-21: "we need an underwater view"); eased, and back up as the head comes out
        const bool sunk = player.waterDepth > 0.0f && eyes.y < player.waterTop - 1.0f;
        underCam += ((sunk ? 1.0f : 0.0f) - underCam) * (1.0f - std::exp(-12.0f * frameDt));
        if (underCam > 0.01f && player.waterDepth > 0.0f) {
            glm::vec3 want = camera.position;
            want.y = glm::mix(want.y, std::min(want.y, player.waterTop - 1.5f), underCam);
            // lowered, a bank may be in the way, or the water may end (a pool standing over lower ground): only as
            // far from the eyes as the water goes
            const glm::vec3 to = want - eyes;
            const float len = glm::length(to);
            if (physics && sunk && len > 0.1f)
                for (float t = 0.5f; t < len + 1.0f; t += 0.5f) {
                    const glm::ivec3 c(glm::floor(eyes + to / len * t));
                    if (physics->blockAt(c.x, c.y, c.z) == BLOCK_WATER) continue;
                    want = eyes + to / len * std::max(0.5f, std::min(len, t - 1.0f));
                    break;
                }
            camera.position = want;
        }
    }

auto PlayerController::reset(const Player& player) -> void {
        intent    = HumanIntent();
        flyMode   = false;
        guarding  = false;
        lastAction     = PlayerAction::None;
        lastActionAge  = 0.0f;
        cameraBack     = 0.0f;
        renderPosition = player.position;
        rollArmed = false;
        rollHeld  = 0.0f;
        snap(player);
    }

auto PlayerController::readModeButtons(Player& player,
                         const GameModeRules& rules,
                         float frameDt) -> void {
        lastActionAge += frameDt;

        // R — draw / sheathe the weapon. Only Survival has
        // a combat stance, so the button does nothing
        // elsewhere.
        if (player.mode == GameMode::Survival &&
            gInput.isPressed(InputAction::DrawWeapon)) {
            player.combatStance = !player.combatStance;
            if (player.combatStance) player.kit.tidy(player.inventory);   // the loadouts, up to date
        }

        // F5 — first / third person. Remembered while combat
        // forces third person, and restored on sheathing.
        if (rules.hasBody &&
            gInput.isPressed(InputAction::CameraToggle))
            thirdPersonWanted = !thirdPersonWanted;

        // Re-read: R may have just changed the stance
        const GameModeRules now = player.rules();

        // ── Combat stance: combat actions ─────────────────
        // Attacks are one-shots in the intent (kept until a
        // physics tick uses them); the guard is held
        guarding = false;
        intent.heavyHeld = false;
        // Start held (Left Alt): the 8 quick options (Survival: the
        // kit is the player's own), drawn or not
        const bool kitQuick = now.hasBody && player.mode == GameMode::Survival &&
                              gInput.isHeld(InputAction::QuickLayer);
        if (kitQuick && !now.combatActions) quickButtons(player);   // so the slotted spells don't need combat mode
        // ── Out of combat: what's in each hand (game/Hands.h) ──
        // The right hand's item on RT / right click (a weapon: heavy; RB
        // swings its light chain, or the mouse's left click while the left
        // hand is empty), the left hand's on LT / left click (first, when
        // both want it). Food is eaten and the MP3 player opened elsewhere
        // (PlayerInteraction, main.cpp); in combat it's the kit's layout
        if (now.hasBody && !player.combatStance && !kitQuick && !player.riding) handButtons(player);
        if (now.combatActions) {
            if (gInput.isPressed(InputAction::UseLeft)) {
                note(PlayerAction::Attack);
                intent.attackLight = true;
            }
            if (gInput.isPressed(InputAction::UseRight)) {
                note(PlayerAction::HeavyAttack);
                intent.attackHeavy = true;
            }
            intent.heavyHeld = gInput.isHeld(InputAction::UseRight);     // held: a heavy charges
            if (kitQuick) quickButtons(player);
            else combatKitButtons(player);
        }
        intent.guard = guarding;

        // ── Toolbar — not while a weapon is drawn ─────────
        // Survival scrolls the player inventory, Test Play
        // the dev inventory (a weapon held in the toolbar can
        // be switched away from)
        if (now.hasBody && !player.combatStance) {
            Inventory& inv = player.activeInventory();
            static const InputAction slots[] = {
                InputAction::ToolbarSlot1, InputAction::ToolbarSlot2,
                InputAction::ToolbarSlot3, InputAction::ToolbarSlot4,
                InputAction::ToolbarSlot5, InputAction::ToolbarSlot6,
                InputAction::ToolbarSlot7, InputAction::ToolbarSlot8,
                InputAction::ToolbarSlot9, InputAction::ToolbarSlot10,
            };
            // 1 and 2 put the off-hand item in the left hand (or
            // take it out); 3..0 and the wheel pick the right hand
            for (int i = 0; i < Inventory::HOTBAR && !slotKeysBlocked && !kitQuick; i++)   // (held: the slot keys pick quick options)
                if (gInput.isPressed(slots[i]))
                    inv.pressHotbarKey(i);
            if (gInput.isPressed(InputAction::CycleOffhand))
                inv.cycleOffhand();
            if (gInput.isPressed(InputAction::ToolbarNext) && !wheelBlocked)
                inv.selectNext();
            if (gInput.isPressed(InputAction::ToolbarPrev) && !wheelBlocked)
                inv.selectPrev();
        }
    }

auto PlayerController::handButtons(Player& player) -> void {
        Inventory& inv = player.activeInventory();
        const ItemDef& R = inv.heldDef();
        const ItemDef& L = gItems.get(inv.offhandItem().itemID);
        const hands::Buttons hb = hands::resolve(R, L, rodOut);
        if (hb.takenOver) return;
        // a hand's own use: a grapple thrown (held: swung), a spellbook cast,
        // a drink drunk, a can thrown (their casts, like the kit's slots)
        auto use = [&](const ItemDef& d, InputAction button) {
            const hands::Kind k = hands::kindOf(d);
            if (k == hands::Kind::Grapple) {
                if (gInput.isPressed(button)) grappleWanted = true;
                if (gInput.isHeld(button)) kitGrappleHeld = true;
            } else if (k == hands::Kind::Spellbook || k == hands::Kind::Drink || k == hands::Kind::Can) {
                if (gInput.isPressed(button)) useKitItem(d.id);
            }
        };
        // the right hand
        if (hb.right == hands::Act::Heavy) {
            if (gInput.isPressed(InputAction::UseRight)) { note(PlayerAction::HeavyAttack); intent.attackHeavy = true; }
            intent.heavyHeld = gInput.isHeld(InputAction::UseRight);
        } else if (hb.right == hands::Act::Use) use(R, InputAction::UseRight);
        if (hb.shoulder == hands::Act::Light &&
            (gInput.isPressed(InputAction::LightAttack) || (hb.mouseLeftSwings && !gInput.padLastUsed() && gInput.isPressed(InputAction::UseLeft)))) {
            note(PlayerAction::Attack);
            intent.attackLight = true;
        }
        // the left hand
        if (!hb.leftWithLeftHand) return;
        if (hb.left == hands::Act::Guard) {
            if (gInput.isPressed(InputAction::UseLeft)) note(PlayerAction::Guard);
            guarding = guarding || gInput.isHeld(InputAction::UseLeft);
        } else if (hb.left == hands::Act::Use) use(L, InputAction::UseLeft);
    }

auto PlayerController::quickButtons(Player& player) -> void {
        for (int i = 0; i < CombatKit::QUICK; i++) {
            InputAction a = (InputAction)((int)InputAction::ToolbarSlot1 + i);
            if (gInput.isPressed(a)) useKitItem(player.kit.quick[i]);
            if (gInput.isHeld(a) && gItems.get(player.kit.quick[i]).grappleRange > 0.0f) kitGrappleHeld = true;
        }
    }

auto PlayerController::combatKitButtons(Player& player) -> void {
        // A weapon held in the toolbar (not drawn with R): Q guards,
        // the number keys stay the hotbar's
        if (!player.combatStance) {
            if (gInput.isPressed(InputAction::Block)) note(PlayerAction::Guard);
            guarding = gInput.isHeld(InputAction::Block);
            return;
        }
        CombatKit& kit = player.kit;
        kit.follow(player.inventory);                    // loadout 1 / 2: the drawn weapon
        uint16_t castItem = 0;
        CombatKit::Special sp = kit.special(player.inventory.weapon().itemID, &castItem);
        if (gInput.isPressed(InputAction::Block)) {
            if (sp == CombatKit::Special::Heavy) { intent.attackHeavy = true; note(PlayerAction::HeavyAttack); }
            else if (sp == CombatKit::Special::Cast) useKitItem(castItem);
            else note(PlayerAction::Guard);
        }
        guarding = sp == CombatKit::Special::Guard && gInput.isHeld(InputAction::Block);
        if (sp == CombatKit::Special::Cast && gInput.isHeld(InputAction::Block) && gItems.get(castItem).grappleRange > 0.0f) kitGrappleHeld = true;
        if (sp == CombatKit::Special::Heavy && gInput.isHeld(InputAction::Block)) intent.heavyHeld = true;   // held: it charges
        const InputAction useKeys[3] = { InputAction::UseSlotX, InputAction::UseSlotY, InputAction::UseSlotB };
        const InputAction cycleKeys[3] = { InputAction::CycleSlotX, InputAction::CycleSlotY, InputAction::CycleSlotB };
        for (int i = 0; i < 3; i++) {
            if (gInput.isPressed(useKeys[i])) useKitItem(kit.slotItem(i));
            if (gInput.isHeld(useKeys[i]) && gItems.get(kit.slotItem(i)).grappleRange > 0.0f) kitGrappleHeld = true;
            if (gInput.isPressed(cycleKeys[i])) kit.cycleSlot(i);
        }
    }

auto PlayerController::readRollButton(const Player& player, float frameDt) -> void {
        if (gInput.isPressed(InputAction::Roll)) {
            rollHeld  = 0.0f;
            rollArmed = true;
            if (!player.grounded) {
                intent.dodge = true;
                rollArmed    = false;
            }
        }

        if (gInput.isHeld(InputAction::Roll))
            rollHeld += frameDt;

        if (gInput.isReleased(InputAction::Roll)) {
            if (rollArmed && rollHeld <= TAP_WINDOW)
                intent.dodge = true;
            rollArmed = false;
        }

        // Sprint once the hold has outlasted the tap window.
        // (If Sprint is rebound to its own key it works
        // immediately, because Roll is then not held.)
        intent.sprint =
            gInput.isHeld(InputAction::Sprint) &&
            (!gInput.isHeld(InputAction::Roll) ||
             rollHeld > TAP_WINDOW);
    }
