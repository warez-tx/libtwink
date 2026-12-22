import unittest

from check_portstate import check_alias_bijection, check_interior_overlaps


class PortStateCheckTests(unittest.TestCase):
    def test_alias_bijection_rejects_distinct_addresses(self):
        relink = [{
            "linker_symbols": {
                "g_gameplayOptionFlags": "0x8017CE5E",
                "g_gameplayModifierFlags": "0x8017D214",
            }
        }]
        bad_state = (
            "#define g_gameplayOptionFlags (g->gameplayModifierFlags)\n"
            "#define g_gameplayModifierFlags (g->gameplayModifierFlags)\n"
        )
        errs = check_alias_bijection(relink, bad_state)
        self.assertEqual(len(errs), 1)
        self.assertIn("gameplayModifierFlags", errs[0])

        good_state = (
            "#define g_gameplayOptionFlags (g->gameplayOptionFlags)\n"
            "#define g_gameplayModifierFlags (g->gameplayModifierFlags)\n"
        )
        self.assertEqual(check_alias_bijection(relink, good_state), [])

    def test_interior_overlap_rejects_split_array_field(self):
        relink = [{
            "linker_symbols": {
                "g_laneKeySlots": "0x8017D258",
                "g_scratchAnimSlots": "0x8017D290",
            }
        }]
        contexts = {
            "StartScratchAnim": {"prefix": "extern int g_laneKeySlots[16];"}
        }
        bad_state = (
            "#define g_laneKeySlots (g->laneKeySlots)\n"
            "#define g_scratchAnimSlots (g->scratchAnimSlots)\n"
        )
        errs = check_interior_overlaps(relink, contexts, bad_state)
        self.assertEqual(len(errs), 1)
        self.assertIn("g_scratchAnimSlots", errs[0])

        good_state = (
            "#define g_laneKeySlots (g->laneKeySlots)\n"
            "#define g_scratchAnimSlots (&g->laneKeySlots[14])\n"
        )
        self.assertEqual(check_interior_overlaps(relink, contexts, good_state), [])


if __name__ == "__main__":
    unittest.main()
