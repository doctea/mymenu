proper dirtying plan / prompt

please investigate and plan for implementing more clever "dirtying" of the screen in order to achieve higher framerates.  the biggest bottleneck is DMA.

low FPS is particularly obvious when there are elements low down on the screen that need to be redrawn very frequently, while there are large areas above them that do not need to be redrawn.  this is because we only track one vertical 'slice' of dirtyness for redrawing, so most of the screen gets re-sent to the display when we could actually skip some rows.

so i was imagining that instead of only tracking a dirty start-y and an end-y, that keeping a list of dirty regions would be faster.  some room for optimisation would then be to combine overlapping or very close regions so that the overhead of setting up DMA for regions that coule be done in a single block does not bite us.

to really solve the problem, however, i think we need to move to something that also accounts for dirty rects on the X axis.  maybe tiled update blocks.

some of the worst affected pages are:-
- the Euclidian Pattern pages, where the EuclidianPatternDisplay renders a large, constantly-updated circle on the left region of the screen, with mostly-static content on the right.  although to complicate matters, there is also a section of the screen above this (a PatternDisplay and LoopMarkerPanel) that will require frequent updates, too.
- pages such as the Pattern X Mod pages, when the S&H overlay is open.  since that overlay constantly updates, and the LoopMarkerPanel is at the top of the screen, the entire screen is effectively refreshed constantly -- but there is a strip of approx 1/4 of the screen that does not always need to update.
- it is also quite bad on the ParameterInputDisplay controls, where large portions of what is displayed do not need to be constantly refreshed, since the only changed part is at the current X location where a new value is drawn, or other settings like bipolar change, and also when ticks wrap around to the start of the new screen and the entire graph needs to be redrawn to take into account the colour change)