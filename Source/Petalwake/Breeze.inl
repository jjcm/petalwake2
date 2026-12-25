// This exact expression is shared by the game and the generated foliage
// materials. Coordinates are world metres. Smaller fronts ride on a broad
// pulse travelling down the valley. Each one slightly veers the wind.
float edgeWave=sin(.0331f*wy-.0164f*wx-.339f*wt);
float slowWave=sin(.0793f*wx+.0523f*wy-.722f*wt+.792f*edgeWave);
float pulse=sin(.257f*wx+.156f*wy-1.926f*wt+.87f*edgeWave+.352f*slowWave);
float crest=saturate((.93f+.882f*slowWave+.63f*pulse)*.553f);
float squall=crest*crest*(3.f-2.f*crest);
float speedMS=1.51f+5.049f*squall+.481f*pulse;
float veer=.532f+.304f*edgeWave+.147f*pulse;
float windX=cos(veer)*speedMS;
float windY=sin(veer)*speedMS;
