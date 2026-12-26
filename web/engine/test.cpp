// Plays many games on the computer, without a browser:
//   g++ -std=gnu++17 -O2 -o /tmp/mstest web/engine/test.cpp && /tmp/mstest
#include "engine.cpp"
#include <chrono>
#include <cstdio>

static int wrong_flags()
{
	int n = 0;
	for(int i=0;i<length*width;i++){n += flagarr[i] && mainarr[i]!=-1;}
	return n;
}

static bool play(const char *name, int method, int l, int w, int b, int games)
{
	int wins = 0, bad = 0, errors = 0, fallbacks = 0; double worst = 0;
	auto t0 = std::chrono::steady_clock::now();
	for(int g=0;g<games;g++)
	{
		ms_new(l, w, b, g+1);
		while(ms_status()==0)
		{
			auto m0 = std::chrono::steady_clock::now();
			if(!ms_ai(method, 1)){errors++; printf("  game %d: %s\n", g+1, ms_error()); break;}
			fallbacks += used_fallback;
			worst = std::max(worst, std::chrono::duration<double>(std::chrono::steady_clock::now()-m0).count());
		}
		wins += ms_status()==1;
		bad += wrong_flags()>0;
	}
	double t = std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
	printf("%-7s method %d: %4d games, %5.1f%% won, %.1f ms/game, slowest move %.0f ms, wrong flags %d, errors %d, fallbacks %d\n",
		name, method, games, 100.0*wins/games, 1000*t/games, 1000*worst, bad, errors, fallbacks);
	return bad==0 && errors==0;
}

static bool check(const char *what, bool ok) { printf("%s: %s\n", ok ? "ok  " : "FAIL", what); return ok; }

int main(int argc, char **argv)
{
	int k = argc>1 ? atoi(argv[1]) : 1000;
	bool ok = true;

	int hits = 0;
	for(int s=1;s<=2000;s++){ms_new(10,10,10,s); ms_flag(0,0); ms_dig(5,5); hits += ms_status()==2;}
	ok &= check("first dig is safe even after a flag", hits==0);

	//put one flag too many around an open number: must be reported, never hang
	int asked = 0, reported = 0;
	for(int s=1;s<=200;s++)
	{
		ms_new(16,30,99,s); ms_dig(8,15);
		for(int i=0;i<480;i++)
		{
			int need = userarr[i]+1, r = i/30, c = i%30, closed = 0;
			if(userarr[i]<=0){continue;}
			for(int y=max(0,r-1);y<=min(15,r+1);y++){for(int x=max(0,c-1);x<=min(29,c+1);x++){closed += userarr[y*30+x]==-2;}}
			if(closed<=need){continue;}
			for(int y=max(0,r-1);y<=min(15,r+1);y++){for(int x=max(0,c-1);x<=min(29,c+1);x++){if(need>0 && userarr[y*30+x]==-2){ms_flag(y,x); need--;}}}
			for(int m=1;m<=3;m+=2){asked++; reported += ms_ai(m,0)==0 || m==1;}
			break;
		}
	}
	printf("      (%d boards)\n", asked/2);
	ok &= check("impossible flags are reported", asked>100 && reported==asked);

	//Methods 2 and 3 count the same arrangements in different ways, so the odds must match.
	//Only method 2 drops arrangements with more mines than are left in the whole board,
	//so compare boards where the border is too small for that to happen.
	int compared = 0, differ = 0;
	for(int s=1;s<=5000;s++)
	{
		ms_new(9,9,16,s); ms_dig(4,4);
		if(ms_status()!=0 || !ms_ai(3,0)){continue;}
		vector<float> three(odds, odds+81);
		int border = 0;
		for(int i=0;i<81;i++){border += three[i]>=0;}
		if(border>16){continue;}
		ms_ai(2,0);
		for(int i=0;i<81;i++){compared += odds[i]>=0; differ += std::fabs(odds[i]-three[i])>1e-6;}
	}
	printf("      (%d cells)\n", compared);
	ok &= check("methods 2 and 3 give the same odds", compared>500 && differ==0);

	//people digging here and there leaves many scattered numbers
	bool fine = true;
	for(int s=1;s<=60;s++)
	{
		ms_new(16,30,60,s); ms_dig(8,15);
		for(int n=0,t=0;n<60 && t<5000;t++){int i = rand()%480; if(mainarr[i]>0){dig(i/30,i%30); n++;}}
		if(ms_status()==0){fine &= ms_ai(3,0)==1;}
	}
	ok &= check("scattered digging is solved", fine);
	ok &= check("bad board sizes are refused", !ms_new(3,3,1,1) && !ms_new(10,10,95,1) && !ms_new(0,20,5,1) && !ms_new(99,99,5,1));

	for(int m : {3,1})
	{
		ok &= play("easy", m, 10,10,10, k);
		ok &= play("medium", m, 16,16,40, k);
		ok &= play("hard", m, 16,30,99, k/2);
	}
	ok &= play("easy", 2, 10,10,10, k/10);
	ok &= play("big", 3, 60,60,650, k/100+1);
	puts(ok ? "ALL OK" : "PROBLEMS");
	return !ok;
}
