// The story on page 10 of the features example. Save a change while the example runs and the
// passage on screen is shown again from the new text. story.h says how a story file is written.

== start
The road out of Millbrook is muddy after the rain. You have {gold} gold and {hp} of {max_hp} health.
@Innkeeper: Heading north? The pass is not kind to strangers.
if start > 1: @Innkeeper: Back again. The fire is still warm.
* Train in the yard [~ strength += 1] -> trained
* Buy a travel cloak [if not cloak] [needs gold >= 15] [~ gold -= 15, cloak = 1] -> start
* Rest by the fire [needs hp < max_hp] [~ hp = max_hp] -> start
* Take the north road -> pass

== trained
You swing the practice sword until your arms ache. Strength is now {strength}.
~ xp += 10
* Back inside -> start

== pass
Rocks have slid across the path. A goat trail climbs round them.
if cloak: Your cloak keeps the wind off.
* Climb the goat trail [check agility vs 12] -> over else slip
* Shift the rocks [check strength vs 14] -> cleared else strain
* Go back to the inn -> start

== slip
Your foot slides on the wet stone and you land hard.
~ hp -= 4
if hp <= 0: -> fainted
* Try again -> pass
* Limp back to the inn -> start

== strain
The rocks will not move. Your back will remember this.
~ hp -= 2
if hp <= 0: -> fainted
* Back -> pass

== cleared
The rocks roll down the slope with a crash. The way is open.
~ xp += 25
-> over

== over
Beyond the pass a valley opens, green and quiet. A merchant waves from a cart.
if over == 1: ~ xp += 15
@Merchant: Coin for a story? I pay well for news from the south.
* Tell them about Millbrook [once] [~ gold += 20] -> over
* Walk on -> END

== fainted
Everything goes dark. You wake by the inn's fire.
~ hp = 1
* Get up -> start
