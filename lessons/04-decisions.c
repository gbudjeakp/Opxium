// Lesson 4: Making decisions
//
// Programs choose what to do with if, else, and switch.

#include <stdio.h>
#include <stdbool.h>

// An enum is a list of named choices. The names are really numbers (0, 1, 2...)
typedef enum {
    STATE_IDLE,
    STATE_WALKING,
    STATE_JUMPING,
    STATE_FALLING
} HeroState;

int main(void) {
    int health = 35;

    // if / else if / else: the first condition that is true wins
    if (health > 70) {
        printf("health: great\n");
    } else if (health > 30) {
        printf("health: ok\n");
    } else {
        printf("health: low!\n");
    }

    // Comparisons give true or false:  ==  !=  <  >  <=  >=
    // (== compares. A single = would STORE, which is a very common mistake.)
    printf("health == 35 ? %d\n", health == 35);
    printf("health != 35 ? %d\n", health != 35);

    // Combine conditions:  &&  means AND,  ||  means OR,  !  means NOT
    bool onGround = true;
    bool jumpPressed = true;
    if (onGround && jumpPressed) printf("the hero jumps\n");
    if (!onGround || health <= 0) printf("(this line does not print)\n");

    // Short form: condition ? value_if_true : value_if_false
    int damage = (health > 50) ? 5 : 10;
    printf("damage taken: %d\n", damage);

    // switch picks one of many cases. break ends a case (forget it and it falls through).
    HeroState state = STATE_JUMPING;
    switch (state) {
        case STATE_IDLE:    printf("standing still\n");  break;
        case STATE_WALKING: printf("walking\n");         break;
        case STATE_JUMPING: printf("in the air, going up\n"); break;
        case STATE_FALLING: printf("falling\n");         break;
    }

    // A curly-brace pair { } is a block. Variables made inside only exist inside.
    if (health < 50) {
        int bonus = 10;               // only exists in this block
        health += bonus;
    }
    printf("health after the bonus: %d\n", health);

    return 0;
}

// Your turn:
//   1. Change health to 90, 50 and 10 and check each message.
//   2. Add STATE_SWIMMING to the enum and a matching case in the switch. If you forget
//      the case, the compiler warns you. That is what -Wall is for.
//   3. Print "can double jump" only if the hero is NOT on the ground AND health > 0.
