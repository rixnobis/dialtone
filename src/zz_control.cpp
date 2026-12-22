	CreateDesk();
	m_glyphs.Init(g_madnightEngine.gpu());

	uint32_t seed = g_madnightEngine.gpu().now();
#ifdef DIALTONE_SEED
	seed = DIALTONE_SEED;
#endif
	g_madnightEngine.m_rand.seed(seed);
	m_tones.Init();
	m_musak.Init();
	m_musak.Start();
	g_voiceLines.Seed(seed ^ 0x2433);
	m_sim.Init(&g_madnightEngine.m_rand, this, seed);

	auto status = m_save.Load(m_sim, m_playSeconds);
	switch (status) {
		case SaveSlot::Status::Loaded:
			Toast(240, "Welcome back. The book is open.");
			break;
		case SaveSlot::Status::Fresh:
			Toast(240, "New game, saving to card 1");
			break;
		case SaveSlot::Status::Corrupt:
			Toast(240, "Save damaged: starting over");
			break;
		case SaveSlot::Status::Unformatted:
			Toast(240, "Card 1 unformatted: not saving");
			break;
		default:
			Toast(240, "No memory card: not saving");
			break;
	}
#ifdef DIALTONE_START_CASH
	if (status != SaveSlot::Status::Loaded) {
		m_sim.DebugCash(DIALTONE_START_CASH);
	}
#endif
#ifdef DIALTONE_FIRSTDONE
	if (status != SaveSlot::Status::Loaded) {
		m_sim.DebugFirstDone();
	}
#endif
#ifdef DIALTONE_SMALLBIZ
	// test builds: DIALTONE_SMALLBIZ=BL, B small business books yours, L numbers left in the last
	if (status != SaveSlot::Status::Loaded) {
#ifndef DIALTONE_CATEGORY
#define DIALTONE_CATEGORY 1
#endif
		m_sim.DebugSmallBusiness(DIALTONE_SMALLBIZ / 10, DIALTONE_SMALLBIZ % 10, DIALTONE_CATEGORY);
	}
#endif
