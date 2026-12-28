/*

Copyright (C) 2015-2018 Night Dive Studios, LLC.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
 
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
 
You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
 
*/
/*
 * $Header: r:/prj/lib/src/fixpp/RCS/fixpp.h 1.45 1994/08/08 18:27:45 ept Exp $
 */

/*
I'd like to dedicate this fixpoint library to Dan and Matt for their inspirational
bravery, and to C++ for being such a complex and neurotic language.
*/


#ifndef __FIXPP_H
#define __FIXPP_H

#include <stdio.h>
#include <stdlib.h>

//#include "mprintf.h"
#include "fix.h"                       // A big thank you to Dan and Matt.


// How many bits to shift an integer up to make it a fixpoint.
// ===========================================================
#ifdef FIXPOINT_SHIFTUP
#define SHIFTUP FIXPOINT_SHIFTUP
#else
#define SHIFTUP 16                     // 16:16 default format.
#endif

#define SHIFTMULTIPLIER (1 << SHIFTUP)


// Here is a nice forward declaration.
// ===================================

class Fixpoint;

#define Q	Fixpoint		// Added by KC for Mac version

// Here are some nice constants.
// ============================================




class Fixpoint
{


public:

   // The data is stored here.
   // ========================
   long val;





   // Some invasive functions to get right at the internal rep.
   // What?  Me not secure?  I'm no fascist.
   // =========================================================

   ulong bits( void );
   void setbits( ulong);






   // Constructors.
   // =============

   Fixpoint() = default;

   // Any whole number.
   constexpr Fixpoint( int i ) : val( (unsigned)i << SHIFTUP ) {}
   constexpr Fixpoint( unsigned i ) : val( i << SHIFTUP ) {}
#ifndef long         // port.h makes it an int where it has 64 bits
   constexpr Fixpoint( long i ) : val( (unsigned long)i << SHIFTUP ) {}
   constexpr Fixpoint( unsigned long i ) : val( i << SHIFTUP ) {}
#endif

   // Only constants, converted by the compiler: there is no FPU.
   consteval Fixpoint( double d ) : val( (long)(d * SHIFTMULTIPLIER) ) {}


   // Conversions.
   // ============

   long to_lint( void ) const;

   int to_int( void ) const;

   fix to_fix( void ) const;

   fixang to_fixang( void ) const;


   // Reverse Conversions.
   // ====================

   void fix_to( fix );

   void fixang_to( fixang );


   // Assignments.
   // ============


      // REMOVED!!!!





   // Arithmetic operators (homogeneous)!!
   // ====================================


   Fixpoint& operator+=( Fixpoint );

   Fixpoint& operator-=( Fixpoint );

   Fixpoint& operator*=( Fixpoint );

   Fixpoint& operator/=( Fixpoint );


   Fixpoint& operator<<=(unsigned int);

   Fixpoint& operator>>=(unsigned int);


   Fixpoint operator-( void ) const ;
   
   Fixpoint operator+( void ) const ;


   int operator<  ( const Fixpoint & ) const ;

   int operator>  ( const Fixpoint & ) const ;

   int operator<= ( const Fixpoint & fp2 ) const ;

   int operator>= ( const Fixpoint & fp2 ) const ;

   int operator== ( const Fixpoint & fp2 ) const ;

   int operator!= ( const Fixpoint & fp2 ) const ;

   // Signed shifts
   // =============

   void shift(int);
   Fixpoint shifted(int) const;


   // Fast comparisons with zero (maybe... perhaps Q(0) isn't so slow after all)
   // (and a trip down memory lane for FORTRAN-ites)
   // ====================================
     
   int gt_zero() const;

   int ge_zero() const;

   int eq_zero() const;

   int ne_zero() const;

   int le_zero() const;

   int lt_zero() const;



   // Friendly math function declarations.
   // ====================================


   friend Fixpoint  sqrt( Fixpoint );
   friend Fixpoint  exp( Fixpoint );
   friend int floor( Fixpoint );
   friend Fixpoint   sin( Fixpoint );
   friend Fixpoint   cos( Fixpoint );
   friend Fixpoint   tan( Fixpoint );
   friend Fixpoint  acos( Fixpoint );
   friend Fixpoint  asin( Fixpoint );
   friend void       sincos( Fixpoint ang, Fixpoint *sn, Fixpoint *cs );
   friend Fixpoint  atan2( Fixpoint, Fixpoint );
   friend Fixpoint  fsin( Fixpoint );
   friend Fixpoint  fcos( Fixpoint );
   friend void      fsincos( Fixpoint ang, Fixpoint *sn, Fixpoint *cs );
   friend Fixpoint   abs( Fixpoint );









} /* Blessed be!! */ ;


// (long)(6.283185306 * 65536) and (long)(0.159154943 * 65536)
constexpr Fixpoint Fixpoint_two_pi = 6.283185306;
constexpr Fixpoint Fixpoint_one_over_two_pi = 0.159154943;


inline ulong Fixpoint::bits( void ) { return (ulong)val; }
inline void Fixpoint::setbits( ulong ul ) { val = ul; }

// ======================================
//
// Math functions.
//
// ======================================






////////////
//        //
//   +=   //
//        //
////////////
inline Fixpoint& Fixpoint::operator+=(Fixpoint fp2 )
{

   val += fp2.val;

   return *this;
}

////////////
//        //
//   -=   //
//        //
////////////
inline Fixpoint& Fixpoint::operator-=(Fixpoint fp2 )
{

   val -= fp2.val;
   return *this;
}

/*
long _fix_do_mult( long val1, long val2 );
#pragma aux _fix_do_mult =    \
   "imul    edx"              \
   "shrd    eax,edx,16"       \
   parm [eax] [edx]           \
   modify [eax edx] ;
*/

////////////
//        //
//   *=   //
//        //
////////////
inline Fixpoint& Fixpoint::operator*=(Fixpoint fp2 )
{
//	CLICK( mul_eq );

//   val = _fix_do_mult( val, fp2.val );
	val = fix_mul(val, fp2.val);
	return *this;
}

/*
long _fix_do_div( long val1, long val2 );
#pragma aux _fix_do_div =     \
   "mov     edx,eax"          \
   "sar     edx,16"           \
   "shl     eax,16"           \
   "idiv    ebx"              \
   parm [eax] [ebx]           \
   modify [eax edx];
*/

////////////
//        //
//   /=   //
//        //
////////////
inline Fixpoint& Fixpoint::operator/=(Fixpoint fp2 )
{

//   val = _fix_do_div(val, fp2.val);
   val = fix_div(val, fp2.val);
   return *this;
}



inline Fixpoint& Fixpoint::operator<<=(unsigned int n)
{  val<<=n;
   return *this;
}

inline Fixpoint& Fixpoint::operator>>=(unsigned int n)
{  val>>=n;
   return *this;
}



inline Fixpoint operator+(const Fixpoint& a, const Fixpoint& b)
{
   
   Fixpoint	c;
   c.val = a.val + b.val;
   return c;
}

inline Fixpoint operator-(const Fixpoint& a, const Fixpoint& b)
{
   Fixpoint	c;
   c.val = a.val - b.val;
   return c;
}

inline Fixpoint operator*(const Fixpoint& a, const Fixpoint& b)
{
   Fixpoint	c;
   c.val = fix_mul(a.val,b.val);
   return c;
}

inline Fixpoint operator/(const Fixpoint& a, const Fixpoint& b)
{
//   a.val=_fix_do_div(a.val,b.val);
   Fixpoint	c;
   c.val= fix_div(a.val,b.val);
   return c;
}


///////////
//       //
//   -   //
//       //
///////////
inline Fixpoint Fixpoint::operator-( void ) const
{
   Fixpoint ans;


   ans . val = - this -> val;

   return ans;
}

///////////
//       //
//   +   //
//       //
///////////
inline Fixpoint Fixpoint::operator+( void ) const
{

   return *this;
}

inline void Fixpoint::shift(int n)
{  if (n>0) val<<=n;
   else if (n<0) val>>=(-n);
}

inline Fixpoint Fixpoint::shifted(int n) const
{  Fixpoint r(*this);
   if (n>0) r.val<<=n;
   else if (n<0) r.val>>=(-n);
   return r;
}

inline Fixpoint operator<<(Fixpoint p,unsigned int n)
{  p.val<<=n;
   return p;
}

inline Fixpoint operator>>(Fixpoint p,unsigned int n)
{  p.val>>=n;
   return p;
}





// Conversions.
// ============

inline long Fixpoint::to_lint( void ) const
{ return val >> SHIFTUP; }

inline int Fixpoint::to_int( void ) const
{ return (int) (val >> SHIFTUP); }

inline fix Fixpoint::to_fix( void ) const
{ return (fix) val; }

inline fixang Fixpoint::to_fixang( void ) const
{
   Fixpoint temp = *this * Fixpoint_one_over_two_pi;

   // for temp, 360 degrees = 1.0.
   // The lower 16 bits of the internal rep is the fixang.

   return (ushort)temp.val;
}



inline void Fixpoint::fix_to( fix f ) { val = f; }

inline void Fixpoint::fixang_to( fixang f )
{
   val = ((long)(short)(f-1))+1;
   *this *= Fixpoint_two_pi;
}







// Comparisons.
// ============


///////////
//       //
//   <   //
//       //
///////////
inline int Fixpoint::operator< ( const Fixpoint & fp2 ) const
{

   return this -> val < fp2.val;
}





///////////
//       //
//   >   //
//       //
///////////
inline int Fixpoint::operator> ( const Fixpoint & fp2 ) const
{

   return this -> val > fp2.val;
}





////////////
//        //
//   <=   //
//        //
////////////
inline int Fixpoint::operator<= ( const Fixpoint & fp2 ) const
{

   return this -> val <= fp2.val;
}




////////////
//        //
//   >=   //
//        //
////////////
inline int Fixpoint::operator>= ( const Fixpoint & fp2 ) const
{

   return this -> val >= fp2.val;
}



////////////
//        //
//   ==   //
//        //
////////////
inline int Fixpoint::operator== ( const Fixpoint & fp2 ) const
{

   return this -> val == fp2.val;
}




////////////
//        //
//   !=   //
//        //
////////////
inline int Fixpoint::operator!= ( const Fixpoint & fp2 ) const
{

   return this -> val != fp2.val;
}


// ======================================
//
// Comparisons with zero
//
// ====================================== 

inline int Fixpoint::gt_zero() const
{  return (val>0);
}

inline int Fixpoint::ge_zero() const
{  return (val>=0);
}

inline int Fixpoint::eq_zero() const
{  return (val==0);
}

inline int Fixpoint::ne_zero() const
{  return (val!=0);
}

inline int Fixpoint::le_zero() const
{  return (val<=0);
}

inline int Fixpoint::lt_zero() const
{  return (val<0);
}




// ====================================================
//
// Math functions.
//
// ====================================================

/*
int _fix_do_mul_div(int a,int b,int c);
#pragma aux _fix_do_mul_div = \
   "imul edx" \
   "idiv ebx" \
   parm [eax] [edx] [ebx] \
   modify [eax edx];
*/

inline Fixpoint mul_div(Fixpoint a,Fixpoint b,Fixpoint c)
{  Fixpoint r;
   r.val = fix_mul_div(a.val,b.val,c.val);
   return r;
}


inline Fixpoint sqrt( Fixpoint a )
{
   Fixpoint ans;

   ans.val = fix_sqrt( a.val );

   return ans;
}


inline Fixpoint exp(Fixpoint a)
{  Fixpoint ans;
   ans.val=fix_exp(a.val);
   return ans;
}

inline int floor( Fixpoint a )
{
   return a.val >> SHIFTUP;
}

inline Fixpoint sin( Fixpoint a )
{
   Fixpoint ans;

   ans.val = fix_sin( a.to_fixang() );

   return ans;
}

inline Fixpoint cos( Fixpoint a )
{
   Fixpoint ans;

   ans.val = fix_cos( a.to_fixang() );

   return ans;
}

inline Fixpoint tan( Fixpoint a )
{
   Fixpoint sn, cs;

   sn = sin( a );
   cs = cos( a );
   if (cs == 0)
      return 0;
   else
      return sn/cs;
}

inline Fixpoint asin( Fixpoint a )
{
   Fixpoint ans;

   ans.fixang_to( fix_asin( a.to_fix() ) );

   return ans;
}

inline Fixpoint acos( Fixpoint a )
{
   Fixpoint ans;

   ans.fixang_to( fix_acos( a.to_fix() ) );

   return ans;
}

inline void sincos( Fixpoint ang, Fixpoint *sn, Fixpoint *cs )
{
   fix fsn, fcs;
   fix_sincos( ang.to_fixang(), &fsn, &fcs );
   sn->val = fsn;
   cs->val = fcs;
}

inline Fixpoint atan2( Fixpoint y, Fixpoint x )
{
   Fixpoint ans;

   ans.fixang_to( fix_atan2( y.to_fix(), x.to_fix() ) );

   return ans;
}


inline Fixpoint fsin( Fixpoint a )
{
   Fixpoint ans;

   ans.val = fix_fastsin( a.to_fixang() );

   return ans;
}

inline Fixpoint fcos( Fixpoint a )
{
   Fixpoint ans;

   ans.val = fix_fastcos( a.to_fixang() );

   return ans;
}

inline void fsincos( Fixpoint ang, Fixpoint *sn, Fixpoint *cs )
{
   fix fsn, fcs;
   fix_fastsincos( ang.to_fixang(), &fsn, &fcs );
   sn->val = fsn;
   cs->val = fcs;
}

inline Fixpoint abs( Fixpoint fp )
{
   Fixpoint ans;

   ans.val = labs( fp.val );

   return ans;
}










#endif /* !__FIXPP_H */
