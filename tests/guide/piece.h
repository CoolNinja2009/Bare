/* What a short piece of code on a page may use without declaring it (tests/guide.cmake). This is read inside the function that the piece
 * is put into, for each piece again, so the values say nothing and nothing may be included here. A piece may declare a name again. */
typedef struct { int id; char name[64]; bool done; float amount; } Item;
static Item  items[100];
static int   item_count, count, selected, page, i;
static float volume, progress;
static bool  open, on, dark, loading;
static char  name[64], text[256];
static const char *title, *path;
static BareFont  font;
static BareImage image;
/* What a page tells to make before the loop. */
static BareDoc   *doc;
static BareShader sky, step, trace;
static BareSound  ding;
static BareScene  scene;
static BareImage  now, next, picture;
void save(void);
