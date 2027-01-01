/* Ambient village conversations. One row per stock wandering villager, ordered
   by the map record offset. No script, item, flag, reward or voice IDs. */
enum { WH_ANY, WH_FIRST, WH_RETURN, WH_MORNING, WH_AFTERNOON, WH_EVENING,
       WH_NIGHT, WH_RAIN, WH_FOG, WH_TAVERN };
enum { WH_ACTORS=10, WH_LINES=13 };
typedef struct {
    uint32_t sequence;
    uint64_t next;
    unsigned stamp[WH_ACTORS][WH_LINES], turns[WH_ACTORS];
} VillageChat;
typedef struct { unsigned condition; const char *speech; } VillageLine;
static const VillageLine village_lines[WH_ACTORS][WH_LINES] = {
    { /* 22 / Cooper */
        {WH_FIRST, "You came through the Mists? And of your own accord, you say?"},
        {WH_RETURN, "Back so soon? I thought you had the good sense to leave before the singing began."},
        {WH_MORNING, "An empty cask is a fine drum. You may tell my boys that it is also a poor way to wake their father."},
        {WH_AFTERNOON, "By this hour they have settled every quarrel in the tavern save the one about who pays."},
        {WH_EVENING, "When there's barely light enough to see the grain, 'tis time to put down the adze."},
        {WH_NIGHT, "There's a light high up in the castle. A poor hour to be sent for more wine."},
        {WH_RAIN, "Hear the rain on that barrel? A loose hoop makes a sound like a bad penny on a plate."},
        {WH_FOG, "I rolled a cask down the lane in a fog like this. A fellow rolled it back, thinking it had no master."},
        {WH_TAVERN, "I know the sound of that tavern door. It wants oil. My wife says I hear it rather too often."},
        {WH_ANY, "The wine was better when my father was alive. Mind you, so was everything else."},
        {WH_ANY, "A Vistana showed me how to mend a split stave with willow. I taught him to whistle through two teeth."},
        {WH_ANY, "They say the fish from Lake Zarovich come packed in salt. All I ever get is the empty barrel."},
        {WH_ANY, "Brandywine improves with age. The same cannot be said of the tales told over it."},
    },
    { /* 23 / Shepherd */
        {WH_FIRST, "Easy there, stranger. My dog would have a word with your boots before I do."},
        {WH_RETURN, "My dog remembers you. See how he leans against your leg? Now you must hold him up."},
        {WH_MORNING, "Lost another ewe last night. Heard her screaming from my bed. You think me a coward for staying indoors?"},
        {WH_AFTERNOON, "The little ones have taken the flock down to drink. By supper I'll have six wet children and dry sheep."},
        {WH_EVENING, "The woods seem near enough to touch at sundown. My sheep know better than to stray so late."},
        {WH_NIGHT, "Listen. A lone wolf howls and waits for an answer. That one has had three."},
        {WH_RAIN, "Wet wool weighs twice what it should. Pity the buyer won't take it so."},
        {WH_FOG, "All those little bells in the mist, yet I can't see a single fleece."},
        {WH_ANY, "The wolves of the Svalich Woods have little fear of men. It is the things that frighten the wolves that concern me."},
        {WH_ANY, "My aunt ties red yarn to the first lamb born in spring. The rest she leaves to the dog."},
        {WH_ANY, "Our youngest can tell each ewe by its bleating. He still calls both his uncles by the same name."},
        {WH_ANY, "The river Ivlis washed away our lower pasture one spring. Fine grass it was, too."},
        {WH_ANY, "When they count my flock for the tax, every lamb is a sheep. When they buy, every sheep is a lamb."},
    },
    { /* 24 / Woodcutter */
        {WH_FIRST, "From the road, are you? You have the burrs of the Svalich Woods on your cloak."},
        {WH_RETURN, "My hands? They ache less in winter. Then I can't feel them at all."},
        {WH_MORNING, "A woodpecker started work before me today. By the sound of it, he'll have that tree down first."},
        {WH_AFTERNOON, "My daughter brings me bread and onions at noon. If she has a favour to ask, there's cheese as well."},
        {WH_EVENING, "Every axe in the valley falls silent at dusk. Yet sometimes you hear one more blow."},
        {WH_NIGHT, "My brother says it's only the rafters settling. I know what timber sounds like at night."},
        {WH_RAIN, "A fine day for the moss. A wretched one for a man with a cartful of wood."},
        {WH_FOG, "The fog holds every sound close. I thought I heard my father call me. He's been dead these twenty years."},
        {WH_ANY, "I set aside the crooked branches for the old folk. They burn just as well and no one misses them."},
        {WH_ANY, "There used to be a hunter who whistled on the way home. In time the birds learned his tune. We hear only the birds now."},
        {WH_ANY, "A wagon of oak went up to the castle once. The carter came back on foot and never drove again."},
        {WH_ANY, "The deer stand quite still when we pass. It's the hares that bolt and give us away."},
        {WH_ANY, "They wanted a straight beam for the council bench. I asked what use it would be among so many crooked men."},
    },
    { /* 25 / Keeper of accounts */
        {WH_FIRST, "Are you buying or selling? Neither? How pleasant to speak to someone who owes me nothing."},
        {WH_RETURN, "I've been thinking. If we speak often enough, one of us will have to buy the other a drink."},
        {WH_MORNING, "I do my sums before breakfast. After a meal I'm inclined to forgive debts."},
        {WH_AFTERNOON, "By noon on market day even the worst apples have their good side turned up."},
        {WH_EVENING, "It costs more in candles than I earn to keep the books after dusk."},
        {WH_NIGHT, "I once had to write a receipt for the Count's man at midnight. He knew the sum to the last copper."},
        {WH_RAIN, "Rain on a ledger! Now half the village will swear the ink ran the wrong way."},
        {WH_FOG, "The mist has swallowed the far end of the street. I wish it joy of my landlord."},
        {WH_ANY, "My father's father paid his taxes to Count Strahd. As did his father before him. A remarkably healthy family, the von Zaroviches."},
        {WH_ANY, "A Vistani woman caught me in an error of two coppers. In her favour, mind you. She gave them back."},
        {WH_ANY, "The smith's eldest has married the baker's youngest. Both households claim to have paid for the feast."},
        {WH_ANY, "A trader once sent me a bill from Vallaki. Beautiful writing. I have it still, since it was meant for someone else."},
        {WH_ANY, "I keep two sets of figures. One for what the Count is owed, the other for what we have."},
    },
    { /* 26 / Beekeeper */
        {WH_FIRST, "Have a care where you put your hand. A bee has taken quite a fancy to your sleeve."},
        {WH_RETURN, "You're learning our ways. You wait now for a fellow to finish what he's saying."},
        {WH_MORNING, "The morning after a death in the family, we tell the bees. My mother said it was only decent."},
        {WH_AFTERNOON, "At midday you can smell the warm wax half a street away. It puts me in mind of summer."},
        {WH_EVENING, "I used to take a taper to church at dusk. These days we say our prayers at home."},
        {WH_NIGHT, "The little ones are afraid of the dark. I let them have a candle and sit with them till it gutters."},
        {WH_RAIN, "A bee caught in the rain clings to the underside of a leaf. Wish I had a leaf big enough."},
        {WH_FOG, "My grandfather thought the Mists rose from the earth like smoke. He'd have called this a small fire."},
        {WH_ANY, "My grandmother used to say that we had offended the gods, long ago. I sometimes wonder what we could possibly have done."},
        {WH_ANY, "I take honey in payment for a swarm and give it back in cakes at weddings."},
        {WH_ANY, "A girl travelling with the Vistani painted a hive for me. All yellow stars on a blue sky."},
        {WH_ANY, "Think of the wax it must take to light Castle Ravenloft. They buy precious little of mine."},
        {WH_ANY, "The old folk recommend honey for a sharp tongue. It has done me very little good."},
    },
    { /* 27 / Painter */
        {WH_FIRST, "Did you notice the red door as you came by? Three coats it took before the old colour ceased to show."},
        {WH_RETURN, "I wondered when I'd see you again. I was trying to recall the colour of your eyes."},
        {WH_MORNING, "I like the village best in the morning. All those shutters opening, one by one."},
        {WH_AFTERNOON, "The light is good now. I can tell the blue thread from the black without holding it against my cheek."},
        {WH_EVENING, "At dusk the roofs all run together. Only the castle stands apart."},
        {WH_NIGHT, "I once saw a face in a dark window. How relieved I was when it yawned at the very moment I did."},
        {WH_RAIN, "There goes my fresh whitewash. See how the rain draws little rivers in it?"},
        {WH_FOG, "In this mist even the brightest door looks grey. I find my way home by the smell of soup."},
        {WH_ANY, "We still paint flowers upon our doorways. My mother taught me how. There are few enough flowers to be seen elsewhere."},
        {WH_ANY, "I traded a painted chest for a little pot of blue from a Vistani caravan. I have yet to find anything worthy of it."},
        {WH_ANY, "My neighbour asked for roses on her wedding chest. Her husband wanted hounds. The hounds are asleep among the roses."},
        {WH_ANY, "We leave a patch of the old paint beneath the latch, where all the hands of the family have been."},
        {WH_ANY, "The mason says that wall is straight. Then every tree in Barovia must be leaning."},
    },
    { /* 28 / Baker */
        {WH_FIRST, "You look as though you've come a long way on a small breakfast."},
        {WH_RETURN, "There you are again. You'll have the neighbours thinking my bread is worth crossing mountains for."},
        {WH_MORNING, "The first loaf out of the oven goes to the children. By the time it cools there's little left to fight over."},
        {WH_AFTERNOON, "We put the beans in the oven when the bread comes out. By supper they're as soft as butter."},
        {WH_EVENING, "I keep the last loaf for whoever comes home latest. Once it was me."},
        {WH_NIGHT, "Do you know what keeps me awake? Next door they are teaching a young man to play the pipes."},
        {WH_RAIN, "What a downpour! On days like this half the village comes to dry its stockings by my oven."},
        {WH_FOG, "My sister says the Mists come down from the mountains. Today I could swear they came up through the cobbles."},
        {WH_ANY, "Grated potatoes make the flour last longer. The crust comes out rather well, too."},
        {WH_ANY, "We cut a cross in the dough as my mother did. She said it let the bread breathe."},
        {WH_ANY, "A Vistani cook and I argued all morning over caraway seed. In the end we baked two loaves and ate both."},
        {WH_ANY, "Salt is dear this year. Every pinch goes into the pot from my own hand."},
        {WH_ANY, "A servant once came for six loaves for the castle. Six! For a house with all those windows."},
    },
    { /* 29 / Midwife */
        {WH_FIRST, "Don't mind my staring. I know most faces here from the hour they first drew breath."},
        {WH_RETURN, "You look a little less pale. Perhaps it's only that I'm growing used to you."},
        {WH_MORNING, "Two little girls born before dawn. Their poor father is still out looking for another cradle."},
        {WH_AFTERNOON, "The women meet at the well after dinner. By then even the sleepiest child has said something worth repeating."},
        {WH_EVENING, "At sundown my mother used to count us twice. Once with her eyes, once with her hands."},
        {WH_NIGHT, "There was a time when I would go out alone at any hour. Now even the bravest husband walks me home."},
        {WH_RAIN, "When the rain drums on the roof the babies sleep soundly. Their mothers sleep better still."},
        {WH_FOG, "A stranger once stepped out of just such a fog carrying a child. Neither of us knew a word the other spoke."},
        {WH_ANY, "I put a sprig of mint beneath a sick child's pillow. Even if it does no good, it smells of the garden."},
        {WH_ANY, "We wash the dead in warm water. I have never been able to bear the thought of cold water for them."},
        {WH_ANY, "A Vistana read my palm and foretold a long journey. I was called to the other end of the village three times that night."},
        {WH_ANY, "The twins have taken to answering to each other's names. I can tell them apart. I won't spoil their fun."},
        {WH_ANY, "I've seen three burgomasters carried to their graves. I don't remember ever hearing a bell toll for a Count."},
    },
    { /* 30 / Cartwright */
        {WH_FIRST, "Forgive the shavings on my coat. The wheel I was fitting had a mind of its own."},
        {WH_RETURN, "One of my apprentices thinks you are royalty in disguise. I told him royalty seldom walks so far."},
        {WH_MORNING, "A cart came in at dawn with a broken shaft. The horse was trembling long after they took off the harness."},
        {WH_AFTERNOON, "My apprentice has been planing the same board since noon. Soon he'll be able to post it under the door."},
        {WH_EVENING, "I'd sooner leave a wagon in a ditch than be on the Old Svalich Road when the light fails."},
        {WH_NIGHT, "At night the sound of wheels carries down from the castle. I find myself counting the turns."},
        {WH_RAIN, "There'll be axles to mend after this rain. The ruts are deep enough to swallow half a wheel."},
        {WH_FOG, "Look at those tracks vanishing in the fog. The horses know the road better than their drivers."},
        {WH_ANY, "My uncle painted the word Krezk on his wagon. I doubt the old thing ever saw the far side of the hill."},
        {WH_ANY, "I know a Vistani wheelwright who can judge a spoke by its note. I still have to take out my rule."},
        {WH_ANY, "They say the wind off Lake Zarovich can turn a loaded cart on its side. A carter told me that, so allow for the load."},
        {WH_ANY, "A man came out of the Mists asking his way to a town I'd never heard of. He laughed when I told him where he was."},
        {WH_ANY, "My first wheel hangs on my father's wall. It's as round as an egg, and he's never been prouder."},
    },
    { /* 31 / Grower */
        {WH_FIRST, "From beyond the mountains? Tell me, do you have as much trouble with crows as we do?"},
        {WH_RETURN, "I was glad to see you coming. My youngest has been asking whether all travellers dress as you do."},
        {WH_MORNING, "We lift the potatoes early, before the children wake. Otherwise each one wants a turn with the fork."},
        {WH_AFTERNOON, "A little sun this afternoon would do wonders for my onions. And for my temper."},
        {WH_EVENING, "My father never turned the earth after sunset. He said the dead deserved a little peace."},
        {WH_NIGHT, "I hear the wolves tonight. Our old dog has crept under the bed, and I'm tempted to join him."},
        {WH_RAIN, "Too wet to dig, too wet to sow. My husband will have to mend the roof from the inside."},
        {WH_FOG, "There's a patch of mist among the cabbages. My little girl thinks the clouds have come down to feed."},
        {WH_ANY, "We bury the roots under straw for winter. Last spring we found a turnip as big as my head."},
        {WH_ANY, "My brother and I quarrel over a strip of ground no wider than your boot. We grow our best beans there."},
        {WH_ANY, "Grandmother feared the dead would walk. Grandfather said that after a lifetime behind the plough he'd earned a good lie down."},
        {WH_ANY, "Last autumn the Vistani brought news of a fine harvest over the mountains. My husband said it was the same news as last year."},
        {WH_ANY, "When the tax man came I hid our best apples under the bed. The children found them first."},
    },
};

/* Unheard lines first, then least recently heard. With each eligible
   cohort tied for age use a private sequence. Never touch Campaign. */
static unsigned village_line(VillageChat *chat, unsigned who, unsigned hour,
                             bool rain, bool fog, bool inn) {
    unsigned when=hour<6 || hour>=21 ? WH_NIGHT : hour<12 ? WH_MORNING :
                  hour<17 ? WH_AFTERNOON : WH_EVENING;
    unsigned candidates[WH_LINES], count=0, oldest=UINT32_MAX;
    for (unsigned j=0;j<WH_LINES;j++) {
        unsigned condition=village_lines[who][j].condition;
        if (!(condition==WH_ANY || condition==when ||
              condition==(chat->turns[who] ? WH_RETURN : WH_FIRST) ||
              (condition==WH_RAIN && rain) || (condition==WH_FOG && fog) ||
              (condition==WH_TAVERN && inn))) continue;
        unsigned age=chat->stamp[who][j];
        if (age<oldest) { oldest=age; count=0; }
        if (age==oldest) candidates[count++]=j;
    }
    chat->sequence=1664525u*chat->sequence+1013904223u;
    unsigned line=candidates[((uint64_t)chat->sequence*count)>>32];
    chat->stamp[who][line]=++chat->turns[who];
    return line;
}

/* House interiors, in original record order. None of these residents
   give quest directions or change the campaign. */
static const struct {
    unsigned type;
    const char *opening, *question, *answer;
} households[] = {
    {71,"Mind the thread across the door.","What sets it ringing?",
     "Nothing. It breaks. Then we know someone came in while we slept."},
    {71,"He ties a fresh thread there every night.","Does it ever break?",
     "Twice this week. Both times I tied it back before he woke."},
    {72,"Sit on the end. The middle sags.","How many sit here?",
     "Six on a Sunday. Three now. I still cut the loaf into six."},
    {79,"I get the heel of the loaf.","Is that the best bit?",
     "It takes the longest to eat. If I go slowly, we all finish together."},
    {73,"I mend coats for the big house.","Do they pay well?",
     "In cloth. Feel the lining of my sleeve. That's what they throw away."},
    {72,"Would you turn that cup round? Handle to the left.","Like this?",
     "Thank you. My wife was left-handed. I like to come in and see it so."},
    {73,"We leave a lamp in that window.","For a traveller?",
     "For the woman opposite. When I put it out, she knows it's safe to come over."},
    {79,"I know which stair creaks.","Which one?",
     "The third. I step on it hard so Grandmother knows it's me."},
    {73,"Keep your boots on. We have water under the boards.","From the roof?",
     "From uphill. They laid those lovely stones at the mansion and sent the rain down here."},
    {72,"My brother laid the paving up there.","Did he do good work?",
     "Aye. The water runs off it quick as a wink. We keep a bucket by our bed."},
    {74,"Shut the door a little. I can see the street in the spoon.","Is someone watching?",
     "The man at the corner. He changes his coat at noon. Same limp, though."},
    {79,"I sleep by the stove now.","Is it warmer there?",
     "I can hear my father singing through the pipe. He thinks I don't remember the words."},
    {73,"I take in washing. Even the priest's.","What does he bring you?",
     "Little blankets, lately. He brings them after dark and pays for the soap himself."},
    {72,"This chair came from next door.","A gift?",
     "For safekeeping. They asked me to mind it one winter. I've worn through the cane twice."},
    {73,"No, leave the shutter loose.","Does the noise help?",
     "The old man next door taps it with his stick each morning. Saves him the walk round."},
    {79,"We play at being wolves in here.","Who gets to be the wolf?",
     "Nobody. We all hide. We're still working out the rest."},
    {79,"You can have my red marble.","What would you like for it?",
     "Tell them outside you lost it to me fair and square."},
    {73,"I've turned the mirror to the wall.","Why turn it round?",
     "I caught myself watching the door in it all through supper. My boy noticed too."},
    {72,"That coat on the peg is stuffed with straw.","Who is it meant to fool?",
     "Anyone who counts shadows on the blind. I'd rather they thought two of us lived here."},
    {76,"We draw the village in the ashes.","Where is this house?",
     "Here, under my thumb. I always rub it out first."},
    {76,"My sister can whistle like a blackbird.","Can you do it too?",
     "Only the answer. We practised till we could find each other in the fog."},
    {75,"I heard the latch go up last night.","Were you afraid?",
     "A little. Then I heard the dog thump his tail. He knew who it was."},
    {75,"Please leave a bit of candle.","Are you reading?",
     "Making a rabbit on the wall for the little one. See? Two fingers for ears."},
    {75,"We keep the good apples under that cloth.","For company?",
     "For the boy who comes for the peelings. If we leave them in the basket he won't take one."},
    {75,"I can tell the time by the cart wheels.","How?",
     "The baker's squeak going out. Coming home he's light enough that they don't."},
    {76,"Don't tell them I was at the window.","What did you see?",
     "The baker putting a loaf on our step. Mother says he never comes down this lane."}
};
