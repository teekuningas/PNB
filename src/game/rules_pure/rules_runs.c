#include "rules_runs.h"
#include "foundation.h"

int is_regular_run(BaseID player_base, int player_is_wounded)
{
    // §41 Juoksu (Run): safe at home base (BASE_HOME_SCORED)
    if (player_base == BASE_HOME_SCORED && player_is_wounded == 0) {
        return 1;
    }
    return 0;
}

int is_run_of_honor(
    BaseID player_base, BaseID player_original_base, int player_is_wounded, int has_made_run_on_third_base,
    int ball_was_hit
)
{
    // §42 Kunniajuoksu (Run of Honor): "Jos lyöjä omalla osutulla lyönnillään saapuu
    // säännönmukaisesti kolmospesälle..."
    // Conditions:
    // 1. Arriving at 3rd base
    // 2. Started at home (was the batter)
    // 3. Not wounded
    // 4. Haven't already scored run of honor
    // 5. Own batted hit (ball_was_hit != 0; advancing on a wild throw without hitting never qualifies)
    if (player_base == BASE_THIRD && player_original_base == BASE_HOME && !player_is_wounded &&
        !has_made_run_on_third_base && ball_was_hit) {
        return 1;
    }
    return 0;
}

int is_displaced_run_of_honor_batter(
    BaseID displaced_base, BaseID player_original_base, int run_of_honor_scored, int has_pending_run_of_honor
)
{
    return displaced_base == BASE_THIRD && player_original_base == BASE_HOME &&
           (run_of_honor_scored != 0 || has_pending_run_of_honor != 0);
}