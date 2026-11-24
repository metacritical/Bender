/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

#ifndef BENDER_VM_SITE_PROFILE_H
#define BENDER_VM_SITE_PROFILE_H

#ifdef BENDER_TTFX_SITE_PROFILE
void bender_site_tick(BenderFunction *func, uint32_t *pc, int op_id);
void bender_site_init(void);
void bender_site_deinit(void);
#define BENDER_SITE_TICK(op) bender_site_tick(func, pc, (op))
#define BENDER_SITE_INIT() bender_site_init()
#define BENDER_SITE_DEINIT() bender_site_deinit()
#else
#define BENDER_SITE_TICK(op) ((void)0)
#define BENDER_SITE_INIT() ((void)0)
#define BENDER_SITE_DEINIT() ((void)0)
#endif
#endif
