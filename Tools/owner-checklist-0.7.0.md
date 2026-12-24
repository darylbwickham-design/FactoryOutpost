# Factory Outpost 0.7.0-dev owner checks

Use the new Factory Outpost profile. Start two fresh saves in it, one for normal onboarding and one for skipped onboarding.

- Check that the build menu shows Outpost and Rift when their native build recipes unlock. Compare cost and unlock timing with vanilla. Rotate the full preview before the first Outpost placement.
- Place the Outpost and upgrade the HUB. Use its Craft Bench, complete a milestone, and confirm the ship and respawn behavior. If placement crashes, keep the profile log and report which hologram and onboarding path you used.
- Build a freestanding Rift and try a separate centre-docked build. Check the one-time construction cost and Space Elevator credit. Connect a belt and a lift to each bank, make a partial delivery, and reload before using Seal and Send.
- Disable and restore selected ports from `/outpost`. Check that disabled ports have no inlet or snap point and that a connected port refuses the change. Repeat the same fixed viewpoint in DX12 and Vulkan, including a Rift in motion.
- Dismantle an independent Outpost beside a built Rift. The Rift should survive. Test the opt-in docked dismantle separately and check the refund. The typed native child-list hook still needs confirmation through the build gun's dismantle path.

Keep gameplay verification pending until each check has an observed result. The first-placement fix removes the two adjusted-receiver virtual hooks implicated in the old build. The old symbols are preserved separately.
