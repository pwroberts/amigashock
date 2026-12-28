/* SPDX-License-Identifier: GPL-3.0-or-later */
// C++ check: a static constructor, a virtual call, new and delete.
struct Body { virtual ~Body() {} virtual int mass() const = 0; };
struct Ball : Body {
	int m;
	Ball(int v) : m(v) {}
	int mass() const override { return m * 2; }
};
struct Init { int v; Init(); };
Init::Init() : v(21) {}
static Init init;

extern "C" int cxx_check(void)
{
	Body *b = new Ball(init.v);
	int r = b->mass();
	delete b;
	return r;
}
