// Minesweeper AI, web version.
//
// The solver below is taken from "Minesweeper AI new gfx final.cpp" in the root
// of this repository. The Windows window, console menu and mouse code are gone;
// web/public/worker.js calls the ms_* functions at the bottom instead.
// web/README.md lists what differs from the original and why.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define API extern "C" EMSCRIPTEN_KEEPALIVE
#else
#define API extern "C"
#endif
using std::vector;
using std::next_permutation;

#define MAX_NB 25	//a closed cell shares numbers only with cells up to 2 away: 5x5

struct SolverError { const char *msg; };
struct TableFull {};
[[noreturn]] static void solver_error(const char *msg) { throw SolverError{msg}; }

int nbombs = 10, length = 10, width = 10;
int *mainarr, *userarr;		//real board; what the player sees (-2 closed, -1 flag)
bool *flagarr, *digarr, *safe_cell_arr;
float *probabilityarr;
bool *number_checked;		//method 3: numbers already worked into the table
float *odds;				//mine chance per cell from the last solve, -1 if unknown
int8_t *overlay;			//animation frame, see emit_cells and emit_odds
int digc = 0, safe_cell_count = 0, nflags = 0, safe = 1, boom_cell = -1;
bool isfirstmove = 1;
bool act = 1;				//0: only work out the odds, do not play the move
bool used_fallback = 0;		//the board was too big for the chosen method
bool frames_on = 0;

int min(int x, int y);
int max(int x, int y);
int get_number_of_bombs(int x, int y);
void reset_probabilityarr();
int is_dug(int r, int c);
void select_random_cell(int &r, int &c);
int remaining_covered_cells(int pc);

#ifdef __EMSCRIPTEN__
EM_JS(void, js_frame, (const int8_t *cells, int n, float progress), {
	if (Module.onFrame) Module.onFrame(HEAP8.slice(cells, cells + n), progress);
});
#else
static void js_frame(const int8_t *, int, float) {}
#endif

//Method 3 frame: 1 pending, 2 being combined, 3 finished, 4 working on it now
static void emit_cells(int perimeter[], int pc, int cellstate[], int nbcells[], int nbcellcount, float progress)
{
	if(!frames_on){return;}
	memset(overlay, 0, length*width);
	for(int i=0;i<pc;i++)
	{
		overlay[perimeter[i*2]*width+perimeter[i*2+1]] = cellstate[i]+1;
	}
	for(int i=0;i<nbcellcount;i++)
	{
		overlay[nbcells[i*2]*width+nbcells[i*2+1]] = 4;
	}
	js_frame(overlay, length*width, progress);
}

//Method 2 frame: 11 to 14, from least to most likely to be a mine so far
static void emit_odds(double parr[], int perimeter[], int pc, int validcombs, float progress)
{
	if(!frames_on || validcombs==0){return;}
	memset(overlay, 0, length*width);
	for(int i=0;i<pc;i++)
	{
		double prob = parr[i]/validcombs;
		overlay[perimeter[i*2]*width+perimeter[i*2+1]] = prob<0.25 ? 11 : prob<0.5 ? 12 : prob<0.75 ? 13 : 14;
	}
	js_frame(overlay, length*width, progress);
}

//Mines are placed on the first dig, never on or next to that cell
void createfixedmines(int r, int c)
{
	int k = 0;
	while(k<nbombs)
	{
		int i = rand()%length;
		int j = rand()%width;
		if((i<=r+1 && i>=r-1) && (j<=c+1 && j>=c-1))
		{
			continue;
		}
		if(mainarr[i*width+j] != -1)
		{
			mainarr[i*width+j] = -1;
			k++;
		}
	}
}

void add_to_safe(int r, int c)
{
	if(safe_cell_arr[r*width+c] == 0)
	{
		safe_cell_arr[r*width+c] = 1;
		safe_cell_count++;
	}
}

void remove_from_safe(int x, int y)
{
	if(safe_cell_arr[x*width+y] == 1)
	{
		safe_cell_arr[x*width+y] = 0;
		safe_cell_count--;	
	}
	
}

void flagcell(int r, int c)
{
	if(flagarr[r*width+c] == 0)
	{
		flagarr[r*width+c] = 1;
		userarr[r*width+c] = -1;
		nflags++;
	}
	
}

void unflagcell(int r, int c)
{
	if(flagarr[r*width+c]==1)
	{
		flagarr[r*width+c] = 0;
		userarr[r*width+c] = -2;
		nflags--;
	}
	 
}

int is_dug(int r, int c)
{
	if(digarr[r*width+c]==1)
	{
		return 1;
	}
	
	return 0;
	
}

void dig_add(int r, int c)
{
	if(digarr[r*width+c] == 0)
	{
		digarr[r*width+c] = 1;
		digc++;
	}
	
}

int dig(int r, int c)
{
	dig_add(r, c);
	
	if(mainarr[r*width+c] == -1)
	{
		safe = 0;
		if(boom_cell<0){boom_cell = r*width+c;}
		return 0;
	}
	
	if(mainarr[r*width+c] > 0)
	{
		return 1;
	}
	
	int i=0, j=0;
	for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
	{
		for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
		{
			if(is_dug(i,j)==1 || flagarr[i*width+j]==1)
			{
				continue;			
			}
			
			dig(i, j);
		}
	}
	
	return 1;
}

int get_number_of_bombs(int x, int y)
{
	int i=0, j=0, val=0;
	for(i = max(0, x-1); i < min(length-1, x+1)+1; i++)
	{
		for(j = max(0, y-1); j < min(width-1, y+1)+1; j++)
		{
			if(!(i==x && j==y))
			{
				if(mainarr[i*width+j] == -1)
				{
					val+=1;
				}
			}
		}
	}
	return val;
}

void assignvalues()
{
	int i=0, j=0;
	for(i=0;i<length;i++)
	{
		for(j=0;j<width;j++)
		{
			if(mainarr[i*width+j] == -1)
			{
				continue;
			}
			mainarr[i*width+j] = get_number_of_bombs(i, j);
		}
	}
}

int min(int x, int y)
{
	if(x<y)
	{
		return x;
	}
	else
	{
		return y;
	}
}

int max(int x, int y)
{
	if(x>y)
	{
		return x;
	}
	else
	{
		return y;
	}
}

void update_user_board()
{
	int i=0, j=0;
	for(i=0;i<length;i++)
	{
		for(j=0;j<width;j++)
		{
			if(flagarr[i*width+j] == 0)
			{
				if(is_dug(i, j)==1)
				{
					userarr[i*width+j] = mainarr[i*width+j];
				}
				else
				{
					userarr[i*width+j] = -2;
				}
			}
			else
			{
				userarr[i*width+j] = -1;
			}
			
		}
	}
}

void change_cell_prob(int x, int y, float p)
{
	if(probabilityarr[x*width+y]<0)
	{
		probabilityarr[x*width+y] = 1;
	}
	probabilityarr[x*width+y] = probabilityarr[x*width+y] + p;
}

void select_random_cell(int &r, int &c)
{
	int i = 0;
	if(userarr[0]==-2)
	{
		r = 0;
		c = 0;
		return;
	}
	
	if(userarr[(length-1)*width]==-2)
	{
		r = length-1;
		c = 0;
		return;
	}
	
	if(userarr[width-1]==-2)
	{
		r = 0;
		c = width-1;
		return;
	}
	
	if(userarr[(length-1)*width + width-1]==-2)
	{
		r = length-1;
		c = width-1;
		return;
	}
	
	
	for(i=1;i<width-1;i++)
	{
		if(userarr[(length-1)*width + i]==-2)
		{
			r = length-1;
			c = i;
			return;
		}
		
		if(userarr[i]==-2)
		{
			r = 0;
			c = i;
			return;
		}
		
	}
	
	for(i=1;i<length-1;i++)
	{
		if(userarr[i*width]==-2)
		{
			r = i;
			c = 0;
			return;
		}
		
		if(userarr[i*width + width-1]==-2)
		{
			r = i;
			c = width-1;
			return;
		}
		
	}
	
	int j=0;
	
	for(i=1;i<length-1;i++)
	{
		for(j=1;j<width-1;j++)
		{
			if(userarr[i*width+j]==-2)
			{
				r = i;
				c = j;
				return;
			}
		}
	}
	solver_error("no cell is left to select");
	
}

void reset_probabilityarr()
{
	int i=0,j=0;
	for(i=0;i<length;i++)
	{
		for(j=0;j<width;j++)
		{
			probabilityarr[i*width+j] = -1;
		}
	}
}

void select_min_prob()
{
	int i=0,j=0,r=0,c=0,counter=0, x=0;
	float min = 10;
	
	for(i=0;i<length;i++)
	{
		for(j=0;j<width;j++)
		{
			if(probabilityarr[i*width+j]<0 || flagarr[i*width+j]==1)
			{
				counter++;
			}
			else
			{
				if(probabilityarr[i*width+j]<min)
				{
					r = i;
					c = j;
					min = probabilityarr[i*width+j];
				}
			}
		}
	}
	
	x = length*width;
	
	if(counter==x)
	{
		select_random_cell(r, c);
	}
	
	
	if(isfirstmove==1)
	{
		isfirstmove = 0;
		createfixedmines(r, c);
		assignvalues();
		reset_probabilityarr();
		dig(r, c);
	}
	else
	{
		dig(r, c);
	}
	reset_probabilityarr();
	
}

void calculate_cell_prob(int x, int y)
{
	int i = 0, j = 0, covered_cell_count=0, mine_count=0;
	int arr[8][2];
	for(i = max(0, x-1); i < min(length-1, x+1)+1; i++)
	{
		for(j = max(0, y-1); j < min(width-1, y+1)+1; j++)
		{
			if(i==x && j==y)
			{
				continue;
			}
			if(userarr[i*width+j]==-2)
			{
				arr[covered_cell_count][0] = i;
				arr[covered_cell_count][1] = j;
				covered_cell_count++;
			}
			if(userarr[i*width+j]==-1)
			{
				mine_count++;
			}
			
		}
	}
	
	if(covered_cell_count==0)
	{
		return;
	}
	float p = 0;
	j = userarr[x*width+y]-mine_count;
	if(j<0)
	{
		solver_error("a number has more flags around it than mines");
	}
	p = (float)(j)/(float)covered_cell_count;
	for(i=0;i<covered_cell_count;i++)
	{
		if(j==0)
		{
			add_to_safe(arr[i][0], arr[i][1]);
		}
		else
		{
			if(p==1)
			{
				flagcell(arr[i][0], arr[i][1]);
			}
			else
			{
				change_cell_prob(arr[i][0], arr[i][1], p);
			}
		}
	}
	
	
	
}

void find_mine_prob()
{
	int i=0, j=0;
	for(i=0;i<length;i++)
	{
		for(j=0;j<width;j++)
		{
			if(userarr[i*width+j]>0)
			{
				calculate_cell_prob(i, j);
			}
		}
	}
}

void make_decision()
{
	if(safe_cell_count>0)
	{
		int i, j;
		for(i=0;i<length;i++)
		{
			for(j=0;j<width;j++)
			{
				if(safe_cell_arr[i*width+j]==1)
				{
					dig(i, j);
					remove_from_safe(i, j);
				}
			}
		}
	}
	else
	{
		select_min_prob();
	}
}

int in_array2D(int x, int y,const int arr[], int c, int dimy)
{
	int i=0, j=0;
	for(i=0;i<c;i++)
	{
		if(arr[i*dimy+0] == x && arr[i*dimy+1] == y)
		{
			return i;
		}
	}
	return -1;
}

void get_neightboring_covered_cells(int x, int y, int arr[], int &ac)
{
	int i=0, j=0;
	for(i = max(0, x-1); i < min(length-1, x+1)+1; i++)
	{
		for(j = max(0, y-1); j < min(width-1, y+1)+1; j++)
		{
			if(i==x && j==y)
			{
				continue;
			}
			else
			{
				if(userarr[i*width+j] == -2 && flagarr[i*width+j]!=1 && in_array2D(i, j, arr, ac, 2)==-1)
				{
					arr[ac*2] = i;
					arr[ac*2+1] = j;
					ac++;
				}
			}
		}
	}
}

int is_mine(int x, int y, const char c[], int perimeter[], int pc)
{
	int i=0, j=0;
	i = in_array2D(x,y,perimeter,pc, 2);
	if(i!=-1)
	{
		if(c[i]==0)
		{
			return 0;
		}
		else
		{
			return 1;
		}
	}
	else
	{
		solver_error("a closed cell is missing from the border list");
		return -1;
	}
}

int check_comb(int x, int y, char combination[], int perimeter[],int pc)
{
	int i=0,j=0,val=0, t = 0;
	for(i = max(0, x-1); i < min(length-1, x+1)+1; i++)
	{
		for(j = max(0, y-1); j < min(width-1, y+1)+1; j++)
		{
			if(i==x && j==y)
			{
				continue;
			}
			else
			{
				if(userarr[i*width+j]==-1)
				{
					val++;
				}
				else
				{
					if(userarr[i*width+j]==-2)
					{
						t = is_mine(i, j, combination, perimeter, pc);
						if(t==1)
						{
							val++;
						}
					}
				}
				
			}
		}
	}
	
	if(val==userarr[x*width+y])
	{
		return 1;
	}
	else
	{
		return 0;
	}
	
}

int is_combination_valid(char combination[], int perimeter[],int pc)
{
	int i=0,j=0, k=0;
	for(i=0;i<length;i++)
	{
		for(j=0;j<width;j++)
		{
			if(userarr[i*width+j]>0)
			{
				k = check_comb(i, j, combination, perimeter, pc);
				if(k==0)
				{
					return 0;
				}
			}
		}
	}
	return 1;
}

int remaining_covered_cells(int pc=0)
{
	return length*width-(digc+nflags+pc);
}

void make_decision(const double parr[], const int perimeter[], const int pc)
{
	if(pc==0)
	{
		int x, y;
		//select_random_cell(x, y);
		do
		{
			x = rand()%length;
			y = rand()%width;
			
		}while(userarr[x*width+y]>-2);
		if(isfirstmove==1)
		{
			isfirstmove = 0;
			createfixedmines(x, y);
			assignvalues();
			reset_probabilityarr();
			dig(x, y);
		}
		else
		{
			dig(x, y);
		}
		return;
	}
	int i=0, j=0,val = 0;
	double minval = 2;
	//Chance of a mine in the cells away from the border. Worked out before any
	//new flags go down, so that no cell is counted twice.
	int other_cells = remaining_covered_cells(pc);
	double other_mines = nbombs-nflags;
	for(i=0;i<pc;i++)
	{
		other_mines -= parr[i];
	}
	for(i=0;i<pc;i++)
	{
		if(parr[i]==1)
		{
			flagcell(perimeter[i*2], perimeter[i*2+1]);
		}
		if(parr[i]==0)
		{
			add_to_safe(perimeter[i*2], perimeter[i*2+1]);
		}
		if(parr[i]<minval)
		{
			minval = parr[i];
		}
	}
	if(safe_cell_count>0)
	{
		for(i=0;i<length;i++)
		{
			for(j=0;j<width;j++)
			{
				if(safe_cell_arr[i*width+j]==1)
				{
					dig(i, j);
					remove_from_safe(i, j);
				}
			}
		}
	}
	else
	{
		int val=0;
		for(i=0;i<pc;i++)
		{
			if(parr[i]==minval)
			{
				val++;
			}
			
		}
		int points_arr[val][2];
		int counter=0;
		for(i=0;i<pc;i++)
		{
			if(parr[i]==minval)
			{
				points_arr[counter][0] = perimeter[i*2];
				points_arr[counter][1] = perimeter[i*2+1];
				counter++;
			}
		}
		double rem_cell_prob = 2;
		if(other_cells>0)
		{
			rem_cell_prob = other_mines>0 ? other_mines/other_cells : 0;
		}
		if(minval>rem_cell_prob)
		{
			i=0;
			j=0;
			val = 0;
			while(1)
			{
				select_random_cell(i, j);
				if(userarr[i*width+j]==-2 && in_array2D(i, j, perimeter, pc, 2)==-1)
				{
					goto digging;
				}
				val++;
				if(val>100)
				{
					break;
				}
			}
			
			for(i=0;i<length;i++)
			{
				for(j=0;j<width;j++)
				{
					if(userarr[i*width+j]==-2 && in_array2D(i, j, perimeter, pc, 2)==-1)
					{
						goto digging;
					}
				}
			}
			
			digging:
				if(isfirstmove==1)
				{
					isfirstmove = 0;
					createfixedmines(i, j);
					assignvalues();
					reset_probabilityarr();
					dig(i, j);
				}
				else
				{
					dig(i, j);
				}
		}
		else
		{
			i = rand()%counter;
			if(isfirstmove==1)
			{
				isfirstmove = 0;
				createfixedmines(points_arr[i][0], points_arr[i][1]);
				assignvalues();
				reset_probabilityarr();
				dig(points_arr[i][0], points_arr[i][1]);
			}
			else
			{
				dig(points_arr[i][0], points_arr[i][1]);
			}
		}
		
	}
	
}

void arb_prob_solve() //Method 1
{
	find_mine_prob();
	make_decision();
}

void perimeter_solve()  //Method 2
{
	
	vector<int> perimeter_v(length*width*2 + 1, 0); int *perimeter = perimeter_v.data();
	int pc=0;
	int i=0,j=0,k=0;
	for(i=0;i<length;i++)
	{
		for(j=0;j<width;j++)
		{
			if(userarr[i*width+j]>0)
			{
				get_neightboring_covered_cells(i, j, perimeter, pc);
			}
		}
	}
	if(pc==0)
	{
		if(act){make_decision(NULL, perimeter, 0);}
		return;
	}
	if(pc>22)
	{
		used_fallback = 1;
		if(act){arb_prob_solve();}
		return;
	}
	
	
	vector<char> combination_v(pc + 1, 0); char *combination = combination_v.data();
	vector<double> parr_v(pc + 1, 0); double *parr = parr_v.data();
	int valid_comb = 0;
	int limit = min(nbombs-nflags, pc);
	float pcomplete = 0;
	
	for(k=0;k<=limit;k++)
	{
		
		for(i=0;i<pc;i++)
		{
			combination[i] = 0;
		}
		i=pc-1;
		j = 0;
		while(j<k)
		{
			combination[i] = 1;
			i--;
			j++;
		}
		do{
			if(is_combination_valid(combination, perimeter, pc)==1)
			{
				for(i=0;i<pc;i++)
				{
					parr[i] += combination[i];
				}
				
				valid_comb++;
				
			}
			
		}while(next_permutation(combination, combination+pc));
		pcomplete = limit>0 ? (float)k/limit : 1;
		emit_odds(parr, perimeter, pc, valid_comb, pcomplete);
				
	}
	if(valid_comb==0)
	{
		solver_error("no arrangement of mines fits the numbers and flags");
	}
	for(i=0;i<pc;i++)
	{
		parr[i] /= valid_comb;
	}
	
	
	for(i=0;i<pc;i++)
	{
		odds[perimeter[i*2]*width+perimeter[i*2+1]] = parr[i];
	}
	if(act){make_decision(parr, perimeter, pc);}
	
}

int number_of_cells_processed(int val ,int cellstate[], int pc)
{
	int num = 0;
	for(int i=0;i<pc;i++)
	{
		if(cellstate[i]==val)
		{
			num++;
		}
	}
	
	return num;
}

//Is there a number next to this cell that has not been worked in yet?
int has_unchecked_number(int r, int c)
{
	int i=0, j=0;
	for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
	{
		for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
		{
			if(userarr[i*width+j]>0 && number_checked[i*width+j]==0)
			{
				return 1;
			}
		}
	}
	return 0;
}

void select_next_cell(int &r, int &c, int cellstate[], int perimeter[], int pc)
{
	int i=0;
	for(i=0;i<pc;i++)
	{
		if(cellstate[i] != 2 && has_unchecked_number(perimeter[i*2], perimeter[i*2+1]))
		{
			r = perimeter[i*2];
			c = perimeter[i*2+1];
			return;
		}
	}
	solver_error("in select_next_cell, all cells are processed");
}

void add_to_nbcells(int r, int c, int nbcells[], int &nbcellcount)
{
	int i=0, j=0;
	for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
	{
		for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
		{
			if(userarr[i*width+j] == -2 && in_array2D(i, j, nbcells, nbcellcount, 2)==-1)
			{
				if(nbcellcount>=MAX_NB)
				{
					solver_error("nbcells array full!");
				}
				nbcells[nbcellcount*2] = i;
				nbcells[nbcellcount*2+1] = j;
				nbcellcount++;
			}
		}
	}
}

//Every number is worked in exactly once, together with all of its closed cells
void get_nbcells(int r, int c, int nbcells[], int &nbcellcount)
{
	int i=0, j=0;
	for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
	{
		for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
		{
			if(userarr[i*width + j] > 0 && number_checked[i*width + j]==0)
			{
				number_checked[i*width + j] = 1;
				add_to_nbcells(i, j, nbcells, nbcellcount);
			}
		}
	}
}

void change_cell_state(int val, int nbcells[], int nbcellcount, int cellstate[], int perimeter[], int pc)
{
	int i=0, j=0;
	for(i=0;i<nbcellcount;i++)
	{
		j = in_array2D(nbcells[i*2], nbcells[i*2+1], perimeter, pc, 2);
		if(j>=0)
		{
			if(cellstate[j]==2)
			{
				solver_error("Neighboring cell");
			}
			cellstate[j] = val;
		}
		else
		{
			solver_error("Neighboring cell");
		}
	}
}

void find_check_cells(int r, int c, int check_cells[], int &checkcellcount)
{
	int i=0, j=0;
	for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
	{
		for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
		{
			if(userarr[i*width + j] >= 0 && in_array2D(i, j, check_cells, checkcellcount, 2)==-1)
			{
				check_cells[checkcellcount*2] = i;
				check_cells[checkcellcount*2+1] = j;
				checkcellcount++;
			}
		}
	}
}

int is_check_cell_valid(int r, int c, char comb[], int nbcells[], int nbcellcount)
{
	int i=0, j=0, k=0;
	int minecount=0, emptycells=0;
	for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
	{
		for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
		{
			if(userarr[i*width+j]==-1)
			{
				minecount++;
			}
			else
			{
				if(userarr[i*width+j] == -2)
				{
					k = in_array2D(i, j, nbcells, nbcellcount, 2);
					if(k>=0)
					{
						if(comb[k]==1)
						{
							minecount++;
						}
					}
					else
					{
						emptycells++;
					}
					
				}
			}
			
		}	
	}
	
	if(emptycells>0)
	{
		i = userarr[r*width+c]-minecount;
		if(i<0)
		{
			return 0;
		}
		if(emptycells>=i)
		{
			return 1;
		}
		else
		{
			return 0;
		}
	}
	else
	{
		if(minecount==userarr[r*width+c])
		{
			return 1;
		}
		return 0;
	}
	
}

int is_local_combination_valid(char comb[], int check_cells[], int checkcellcount, int nbcells[], int nbcellcount)
{
	int i=0,j=0;
	for(i=0;i<checkcellcount; i++)
	{
		j = j + is_check_cell_valid(check_cells[i*2], check_cells[i*2+1], comb, nbcells, nbcellcount);
	}
	
	if(j==checkcellcount)
	{
		return 1;
	}
	
	return 0;
	
}

int in_array1D(int x, int pos, int arr[], int arrcount, int dimy)
{
	int i=0;
	for(i=0;i<arrcount;i++)
	{
		if(arr[i*dimy+pos] == x)
		{
			return i;
		}
	}
	return -1;
}

void add_row_to_table(double arr[], double table[], int &tablecount, int tablerowsize, int tablesize)
{
	int i=0;
	if(tablecount>=tablesize)
	{
		throw TableFull();
	}
	for(i=0;i<tablerowsize;i++)
	{
		table[tablecount*tablerowsize+i] = arr[i];
	}
	tablecount++;
}

int does_comb_fit(int tablerow_no, char comb[], int perimeter[], int pc, int nbcells[], int nbcellcount, double table1[], int &table1count, double table2[], int &table2count, int tablerowsize, int tablesize)
{
	int i=0,j=0,k=0;
	vector<int> arr_v(nbcellcount*2 + 1, 0); int *arr = arr_v.data();
	int c=0;
	
	
	for(i=0;i<nbcellcount;i++)
	{
		j = in_array2D(nbcells[i*2], nbcells[i*2+1], perimeter, pc, 2);
		if(j==-1)
		{
			solver_error("In does_comb_fit the nbcell");
		}
		if(table1[tablerow_no*tablerowsize+j] == -1)
		{
			if(c>=nbcellcount)
			{
				solver_error("In does_comb_fit, array limit is reached!");
			}
			arr[2*c] = j;
			arr[2*c+1] = comb[i];
			c++;
			k++;
		}
		else
		{
			if(table1[tablerow_no*tablerowsize+j] == (int)comb[i])
			{
				k++;
			}
		}
	}
	if(k == nbcellcount)
	{
		double temptable[tablerowsize];
		for(i=0;i<tablerowsize;i++)
		{
			if(table1[tablerow_no*tablerowsize + i]==-1)
			{
				j=in_array1D(i, 0, arr, c, 2);
				if(j>=0)
				{
					temptable[i] = arr[2*j+1];
				}
				else
				{
					temptable[i] = -1;
				}
			}
			else
			{
				temptable[i] = table1[tablerow_no*tablerowsize + i];
			}
		}
		
		add_row_to_table(temptable, table2, table2count, tablerowsize, tablesize);
		return 1;
	}
	return 0;
}

void add_table1row_to_table2(int val, int rno, double table1[], int table1count, double table2[], int &table2count, int tablerowsize, int tablesize)
{
	add_row_to_table(table1 + rno*tablerowsize, table2, table2count, tablerowsize, tablesize);
}

void fit_to_table(char comb[], int perimeter[], int pc, int nbcells[], int nbcellcount, double table1[], int &table1count, double table2[], int &table2count, int tablerowsize, int tablesize)
{
	int i=0,j=0;
	if(table1count == 0)
	{
		for(i=0;i<nbcellcount;i++)
		{
			j = in_array2D(nbcells[i*2], nbcells[i*2+1], perimeter, pc, 2);
			if(j==-1)
			{
				solver_error("In fit_to_table, the nbcell");
			}
			if(table2count>=tablesize)
			{
				solver_error("In fit_to_table, Table 2 is full!");
			}
			table2[table2count*tablerowsize+j] = comb[i];
		}
		table2count++;
	}
	else
	{
		for(i=0;i<table1count;i++)
		{
			if(does_comb_fit(i, comb, perimeter, pc, nbcells, nbcellcount, table1, table1count, table2, table2count, tablerowsize, tablesize)==1)
			{
				//(1, i, table1, table1count, table2, table2count, tablerowsize, tablesize);
			}
			else
			{
			}
		}
	}
}

static void fit_branch(int k, char comb[], int minesused, int check_cells[], int checkcellcount, int perimeter[], int pc, int nbcells[], int nbcellcount, double table1[], int &table1count, double table2[], int &table2count, int tablerowsize, int tablesize)
{
	if(minesused>nbombs-nflags)
	{
		return;
	}
	if(is_local_combination_valid(comb, check_cells, checkcellcount, nbcells, k)==0)
	{
		return;
	}
	if(k==nbcellcount)
	{
		fit_to_table(comb, perimeter, pc, nbcells, nbcellcount, table1, table1count, table2, table2count, tablerowsize, tablesize);
		return;
	}
	for(int v=0;v<=1;v++)
	{
		comb[k] = v;
		fit_branch(k+1, comb, minesused+v, check_cells, checkcellcount, perimeter, pc, nbcells, nbcellcount, table1, table1count, table2, table2count, tablerowsize, tablesize);
	}
}

void fit(int perimeter[], int pc, int nbcells[], int nbcellcount, double table1[], int &table1count, double table2[], int &table2count, int tablerowsize, int tablesize)
{
	int check_cells[MAX_NB*8*2] = {0}; //Assuming 8 check cells for every nbcell
	int checkcellcount=0;
	char comb[MAX_NB+1] = {0};

	//Get all the cells which determine if a combination is valid or not
	for(int i=0;i<nbcellcount;i++)
	{
		find_check_cells(nbcells[i*2], nbcells[i*2+1], check_cells, checkcellcount);
	}

	fit_branch(0, comb, 0, check_cells, checkcellcount, perimeter, pc, nbcells, nbcellcount, table1, table1count, table2, table2count, tablerowsize, tablesize);

	if(table2count==0)
	{
		solver_error("no arrangement of mines fits the numbers and flags");
	}
}

void reset_table(double table[], int &tablecount, int tablerowsize, int tablesize)
{
	int i=0,j=0;
	for(i=0;i<tablecount;i++)
	{
		for(j=0;j<tablerowsize;j++)
		{
			if(j==tablerowsize-1)
			{
				table[i*tablerowsize+j] = 1;
			}
			else
			{
				table[i*tablerowsize+j] = -1;
			}
		}
	}
	tablecount = 0;
}

void shift_table2_to_table1(double table1[], int &table1count, double table2[], int &table2count, int tablerowsize, int tablesize)
{
	reset_table(table1, table1count, tablerowsize, tablesize);
	int i=0,j=0;
	
	for(i=0;i<table2count;i++)
	{
		for(j=0;j<tablerowsize;j++)
		{
			table1[i*tablerowsize+j] = table2[i*tablerowsize+j];
		}
	}
	table1count = table2count;
	reset_table(table2, table2count, tablerowsize, tablesize);
	
}


int is_cell_processed(int r, int c)
{
	return !has_unchecked_number(r, c);
}

int str_match_row(int r1, int r2, int cellstate[], double table1[], int table1count, int tablerowsize, int tablesize)
{
	int i=0,j=0;
	if(table1count==0)
	{
		solver_error("table is empty");
	}
	for(i=0;i<tablerowsize-1;i++)
	{
		if(cellstate[i]==2)
		{
			continue;
		}
		if(table1[r1*tablerowsize+i] != table1[r2*tablerowsize+i])
		{
			return 0;
		}
	}
	return 1;
}

void combine_rows(int r1, int combarr[], int combarrcount,int cellstate[], double table[], int &tablecount, int tablerowsize, int tablesize)
{
	int i=0,j=0,k=0;
	for(i=0;i<combarrcount;i++)
	{
		for(j=0;j<tablerowsize;j++)
		{
			if(j==tablerowsize-1)
			{
				table[r1*tablerowsize+j] = table[r1*tablerowsize+j] + table[combarr[i]*tablerowsize+j];
				continue;
			}
			if(cellstate[j] == 2)
			{
				if(table[r1*tablerowsize+j]==-1)
				{
					solver_error("table values are negative");
				}
				table[r1*tablerowsize+j] = table[r1*tablerowsize+j] + table[combarr[i]*tablerowsize+j];
			}
		}
	}
}

void shrink_table1(int cellstate[], int perimeter[], int pc, double table1[], int &table1count, double table2[], int &table2count, int tablerowsize, int tablesize)
{
	int i=0,j=0,k=0;
	
	for(i=0;i<pc;i++)
	{
		if(cellstate[i] == 1)
		{
			if(is_cell_processed(perimeter[i*2], perimeter[i*2+1])==1)
			{
				cellstate[i] = 2;
				for(j=0;j<table1count;j++)
				{
					table1[j*tablerowsize+i] = table1[j*tablerowsize+i]*table1[(j+1)*tablerowsize-1];
				}
			}
		}
	}
	
	//Now lets shrink the table
	vector<int> combarr_v(tablesize + 1, 0); int *combarr = combarr_v.data();
	int combarrcount = 0;
	
	vector<int> alreadymatched_v(tablesize + 1, 0); int *alreadymatched = alreadymatched_v.data(), alreadymatchedcount = 0;
	
	for(i=0;i<table1count-1;i++)
	{
		if(in_array1D(i, 0, alreadymatched, alreadymatchedcount, 1)>=0)
		{
			continue;
		}
		for(j=i+1;j<table1count;j++)
		{
			if(str_match_row(i, j, cellstate, table1, table1count, tablerowsize, tablesize)==1)
			{
				if(in_array1D(i, 0, alreadymatched, alreadymatchedcount, 1)<0)
				{
					alreadymatched[alreadymatchedcount] = i;
					alreadymatchedcount++;
				}
				k++;
				if(combarrcount>=tablesize || alreadymatchedcount>=tablesize)
				{
					solver_error("In shrink_table1, an array has exceeded size limit");
					
				}
				combarr[combarrcount] = j;
				combarrcount++;
				alreadymatched[alreadymatchedcount] = j;
				alreadymatchedcount++;
				
				
			}
		}
		if(k>0)
		{
			combine_rows(i, combarr, combarrcount, cellstate, table1, table1count, tablerowsize, tablesize);
			add_table1row_to_table2(0, i, table1, table1count, table2, table2count, tablerowsize, tablesize);
		}
		k=0;
		combarrcount=0;
	}
	if(table2count==0) // No matching rows
	{
		return;
	}
	
	//Lets add the remaining unmatched combinations in table1 also to table2
	for(i=0;i<table1count;i++)
	{
		if(in_array1D(i, 0, alreadymatched, alreadymatchedcount, 1)==-1)
		{
			add_table1row_to_table2(0, i, table1, table1count, table2, table2count, tablerowsize, tablesize);
		}
	}
	
	
	
	//Now lets transfer the shrinked table back to table1
	shift_table2_to_table1(table1, table1count, table2, table2count, tablerowsize, tablesize);
	
}

void sort_perimeter(int perimeter[], int pc)
{
	int temp_perimeter[pc*2];
	int temppc = 0;
	int i=0,j=0,k=0,r=0,c=0;
	
	for(k=0;k<pc;k++)
	{
		r = perimeter[k*2];
		c = perimeter[k*2+1];
		for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
		{
			for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
			{
				if(in_array2D(i, j, perimeter, pc, 2)>=0)
				{
					if(in_array2D(i, j, temp_perimeter, temppc, 2)==-1)
					{
						temp_perimeter[temppc*2]=i;
						temp_perimeter[temppc*2+1]=j;
						temppc++;
					}
					else
					{
					}
				}
				else
				{
				}
			}
		}
	}
	
	if(temppc!=pc)
	{
		solver_error("sort_perimeter The temppc");
	}
	//copy the array back to perimeter array
	
	for(i=0;i<pc;i++)
	{
		perimeter[i*2] = temp_perimeter[i*2];
		perimeter[i*2+1] = temp_perimeter[i*2+1];
	}
	
}

void chunk_solve()	//method 3
{
	
	vector<int> perimeter_v(length*width*2 + 1, 0); int *perimeter = perimeter_v.data();
	int pc=0;
	int i=0,j=0,k=0;
	for(i=0;i<length;i++)
	{
		for(j=0;j<width;j++)
		{
			if(userarr[i*width+j]>0)
			{
				get_neightboring_covered_cells(i, j, perimeter, pc);
			}
		}
	}
	//We sort the perimeter to get the neighboring cells together
	sort_perimeter(perimeter, pc);
	
	sort_perimeter(perimeter, pc);
	if(pc==0)	//Nothing is open yet, or no numbered cell touches a closed one
	{
		if(act){make_decision(NULL, perimeter, 0);}
		return;
	}
	
	//We start the new algorithm
	int tablesize = 4096, tablerowsize = pc+1;
	vector<double> table1_v((size_t)tablerowsize*tablesize), table2_v((size_t)tablerowsize*tablesize);
	double *table1 = table1_v.data(); int table1count=tablesize;
	double *table2 = table2_v.data(); int table2count=tablesize;
	vector<int> cellstate_v(pc + 1, 0); int *cellstate = cellstate_v.data(); //0 for pending, 1 for calulated at least once, 2 for completed calculation
	
	
	int nbcells[MAX_NB*2];
	int nbcellcount = 0;
	int r, c;
	
	reset_table(table1, table1count, tablerowsize, tablesize);
	reset_table(table2, table2count, tablerowsize, tablesize);
	
	memset(number_checked, 0, length*width);
	int n_cells_processed = number_of_cells_processed(2, cellstate, pc);
	
	
	while(n_cells_processed<pc)
	{
		
		select_next_cell(r, c, cellstate, perimeter, pc);
		
		get_nbcells(r, c, nbcells, nbcellcount);
		
		
		emit_cells(perimeter, pc, cellstate, nbcells, nbcellcount, (float)n_cells_processed/pc);
		
		
		change_cell_state(1, nbcells, nbcellcount, cellstate, perimeter, pc);
		
		fit(perimeter, pc, nbcells, nbcellcount, table1, table1count, table2, table2count, tablerowsize, tablesize);
		
		shift_table2_to_table1(table1, table1count, table2, table2count, tablerowsize, tablesize);
		
		shrink_table1(cellstate, perimeter, pc, table1, table1count, table2, table2count, tablerowsize, tablesize);
		
		nbcellcount = 0;
		
		n_cells_processed=number_of_cells_processed(2, cellstate, pc);
	}
	
	emit_cells(perimeter, pc, cellstate, nbcells, nbcellcount, 1);
	
	vector<double> parr_v(pc + 1, 0); double *parr = parr_v.data();
	double valid_comb = table1[tablerowsize-1];
	for(i=0;i<pc;i++)
	{
		parr[i] = table1[i]/valid_comb;
	}
	
	
	for(i=0;i<pc;i++)
	{
		odds[perimeter[i*2]*width+perimeter[i*2+1]] = parr[i];
	}
	if(act){make_decision(parr, perimeter, pc);}
	
}

void multi_click(int r, int c)
{
	int i, j, mc=0, ucc=0;
	if(userarr[r*width+c]==-2)
	{
		dig(r, c);
		return;
	}
	
	for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
	{
		for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
		{
			if(i==r && j==c)
			{
				continue;
			}
			if(userarr[i*width+j]==-1)
			{
				mc++;
			}
			if(userarr[i*width+j]>=0)
			{
				ucc++;
			}
		}
	}
	if(ucc+mc==8)
	{
		return;
	}
	if(mc!=userarr[r*width+c])
	{
		return;
	}
	for(i = max(0, r-1); i < min(length-1, r+1)+1; i++)
	{
		for(j = max(0, c-1); j < min(width-1, c+1)+1; j++)
		{
			if(i==r && j==c)
			{
				continue;
			}
			else
			{
				if(userarr[i*width+j]==-2)
				{
					dig(i, j);
				}
			}
		}
	}

}

/* ---- called from worker.js ---- */

static const char *last_error = "";

API int ms_new(int l, int w, int b, unsigned int seed)
{
	if(l<1 || w<1 || l>60 || w>60 || l*w<10 || b<1 || b>l*w-9){return 0;}
	length = l; width = w; nbombs = b;
	int n = l*w;
	delete [] mainarr; delete [] userarr; delete [] flagarr; delete [] digarr;
	delete [] safe_cell_arr; delete [] probabilityarr; delete [] odds; delete [] number_checked; delete [] overlay;
	mainarr = new int[n](); userarr = new int[n]; flagarr = new bool[n](); digarr = new bool[n]();
	safe_cell_arr = new bool[n](); probabilityarr = new float[n]; odds = new float[n]; number_checked = new bool[n](); overlay = new int8_t[n]();
	for(int i=0;i<n;i++){userarr[i] = -2; odds[i] = -1;}
	reset_probabilityarr();
	digc = safe_cell_count = nflags = 0; safe = 1; boom_cell = -1; isfirstmove = 1;
	srand(seed);
	return 1;
}

//0 playing, 1 won, 2 lost
API int ms_status() { return !safe ? 2 : digc>=length*width-nbombs ? 1 : 0; }
API int ms_mines_left() { return nbombs-nflags; }
API int ms_boom() { return boom_cell; }
API int *ms_board() { update_user_board(); return userarr; }
API int *ms_mines() { return mainarr; }		//for showing the board once the game is over
API float *ms_odds() { return odds; }
API int ms_used_fallback() { return used_fallback; }
API const char *ms_error() { return last_error; }
API void ms_frames(int on) { frames_on = on; }

API void ms_dig(int r, int c)
{
	if(r<0 || c<0 || r>=length || c>=width || ms_status()!=0 || flagarr[r*width+c]){return;}
	if(isfirstmove==1)
	{
		isfirstmove = 0;
		createfixedmines(r, c);
		assignvalues();
	}
	update_user_board();
	multi_click(r, c);
	update_user_board();
}

API void ms_flag(int r, int c)
{
	if(r<0 || c<0 || r>=length || c>=width || ms_status()!=0 || is_dug(r, c)){return;}
	if(flagarr[r*width+c]){unflagcell(r, c);}else{flagcell(r, c);}
}

//1 done, 0 could not solve (see ms_error)
API int ms_ai(int method, int play)
{
	if(ms_status()!=0){return 1;}
	act = play; used_fallback = 0; last_error = "";
	memset(safe_cell_arr, 0, length*width); safe_cell_count = 0;
	for(int i=0;i<length*width;i++){odds[i] = -1;}
	reset_probabilityarr();
	update_user_board();
	try
	{
		if(method==1){if(act){arb_prob_solve();}}
		else if(method==2){perimeter_solve();}
		else
		{
			try{chunk_solve();}
			catch(TableFull&){used_fallback = 1; if(act){arb_prob_solve();}}
		}
	}
	catch(SolverError &e){last_error = e.msg; update_user_board(); return 0;}
	update_user_board();
	return 1;
}
