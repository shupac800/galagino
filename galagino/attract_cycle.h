#pragma once
// From the exact local ROMs, using 180 seconds of emulated frames per game.
// These signatures mark a distinctive early title screen, not gameplay.
// Its next appearance after leaving it marks a completed attract cycle.
typedef struct { unsigned short index; unsigned char tile; } AttractTile;
static const AttractTile pacmanAttract[] = {
  {707,67},{675,72},{643,65},{611,82},{579,65},{547,67},{515,84},{483,69},
  {451,82},{387,58},{323,78},{291,73},{259,67},{227,75},{195,78},{163,65},
  {131,77},{99,69},{613,64}
};
static const AttractTile galagaAttract[] = {
  {578,16},{546,10},{514,21},{482,10},{450,16},{418,10},{677,38},{645,38},
  {581,28},{549,12},{517,24},{485,27},{453,14},{389,38},{357,38},{522,36}
};
static const AttractTile digdugAttract[] = {
  {866,12},{834,12},{867,12},{835,12},{868,3},{836,2},{869,3},{837,2},{870,3},
  {838,2},{418,127},{132,127},{873,127}
};

typedef struct { int seen, away, matching; } AttractCycle;
static int attract_cycle_tick(AttractCycle *s, const AttractTile *tiles,
                              unsigned count, const unsigned char *vram) {
  unsigned j;
  for(j=0;j<count;++j)
    if((vram[tiles[j].index]&127)!=tiles[j].tile) break;
  if(j!=count) {
    s->matching=0;
    if(s->seen && s->away<180) ++s->away;
    return 0;
  }
  if(++s->matching<5) return 0;
  if(s->seen && s->away>=180) return 1;
  s->seen=1;
  s->away=0;
  return 0;
}
