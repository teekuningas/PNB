#include "rules_side_change.h"

int designate_last_batter(int last_regular_batter_index, int current_designation)
{
    if (last_regular_batter_index == -1) return current_designation;
    return last_regular_batter_index;
}

int is_last_batter_turn_reached(
    int designated_index, int has_batted_again, int runs_in_the_inning, int next_in_order_index, int regular_in_turn
)
{
    if (designated_index == -1) return 0;

    if (runs_in_the_inning < 2) {
        return !regular_in_turn && next_in_order_index == designated_index; // §12(2)
    }
    return has_batted_again; // §12(3)
}

int is_current_batter_last_batter(
    int designated_index, int has_batted_again, int runs_in_the_inning, int next_after_current_index, int jokers_left
)
{
    if (jokers_left > 0) return 0;
    return is_last_batter_turn_reached(
        designated_index, has_batted_again, runs_in_the_inning, next_after_current_index, 0
    );
}
