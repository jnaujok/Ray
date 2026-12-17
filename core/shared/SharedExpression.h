/*************************************************************************
*   SharedExpression                                                     *
*                                                                        *
*   The stack machine that runs a compiled formula (CExpression's        *
*   program, 2026-alpha-0.38.4.17), shared by the CPU and the GPU: the   *
*   CPU runs it in double, the GPU in float. Run works out the value;    *
*   run on TDual it carries the slope along x, y and z through every     *
*   step too, exactly, for normals. Each operation is the one            *
*   CExpression made, in its order, so the CPU's images stay the same.   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_EXPRESSION_H
#define RAY_SHARED_EXPRESSION_H

#include "RayShared.h"

namespace RayShared
{
        /// One step of a program: an operation and, for a constant, its
        /// number.
    struct SExprOp
    {
        int     nCode;
        double  nValue;
    };

    enum EExprOp
    {
        EXPR_CONST, EXPR_X, EXPR_Y, EXPR_Z, EXPR_NEG, EXPR_ADD, EXPR_SUB, EXPR_MUL, EXPR_DIV, EXPR_POW,
        EXPR_SIN, EXPR_COS, EXPR_TAN, EXPR_ASIN, EXPR_ACOS, EXPR_ATAN, EXPR_ATAN2, EXPR_SQRT, EXPR_ABS, EXPR_EXP, EXPR_LOG,
        EXPR_MIN, EXPR_MAX, EXPR_FLOOR, EXPR_CLAMP, EXPR_MIX, EXPR_SMOOTHSTEP
    };

    enum { EXPR_MAX_DEPTH = 64 };   // the deepest a program's stack may go

        /// A value and its slope along x, y and z.
    template <class T> struct TDual
    {
        T   v;
        T   g[ 3 ];
    };

    namespace Expr
    {
        RAY_HD_INLINE double Atan( double a ) { return atan( a ); }
        RAY_HD_INLINE float  Atan( float a ) { return atanf( a ); }
        RAY_HD_INLINE double Ln( double a ) { return log( a ); }
        RAY_HD_INLINE float  Ln( float a ) { return logf( a ); }

            // The scalar operations, as CExpression made them.
        template <class T> RAY_HD_INLINE T Constant( double n, T * ) { return (T)n; }
        template <class T> RAY_HD_INLINE T Add( T a, T b ) { return a + b; }
        template <class T> RAY_HD_INLINE T Sub( T a, T b ) { return a - b; }
        template <class T> RAY_HD_INLINE T Mul( T a, T b ) { return a * b; }
        template <class T> RAY_HD_INLINE T Div( T a, T b ) { return a / b; }
        template <class T> RAY_HD_INLINE T Neg( T a ) { return -a; }
        template <class T> RAY_HD_INLINE T Pow( T a, T b ) { return RayShared::Pow( a, b ); }
        template <class T> RAY_HD_INLINE T Sin( T a ) { return RayShared::Sin( a ); }
        template <class T> RAY_HD_INLINE T Cos( T a ) { return RayShared::Cos( a ); }
        template <class T> RAY_HD_INLINE T Tan( T a ) { return RayShared::Tan( a ); }
        template <class T> RAY_HD_INLINE T Asin( T a ) { return RayShared::Asin( a ); }
        template <class T> RAY_HD_INLINE T Acos( T a ) { return RayShared::Acos( a ); }
        template <class T> RAY_HD_INLINE T Atan1( T a ) { return Atan( a ); }
        template <class T> RAY_HD_INLINE T Atan2( T a, T b ) { return RayShared::Atan2( a, b ); }
        template <class T> RAY_HD_INLINE T Sqrt( T a ) { return RayShared::Sqrt( a ); }
        template <class T> RAY_HD_INLINE T Abs( T a ) { return RayShared::Abs( a ); }
        template <class T> RAY_HD_INLINE T Exp( T a ) { return RayShared::Exp( a ); }
        template <class T> RAY_HD_INLINE T Log( T a ) { return Ln( a ); }
        template <class T> RAY_HD_INLINE T Floor( T a ) { return RayShared::Floor( a ); }
        template <class T> RAY_HD_INLINE T Min( T a, T b ) { return ( b < a ) ? b : a; }
        template <class T> RAY_HD_INLINE T Max( T a, T b ) { return ( b > a ) ? b : a; }

            // The same on values with slopes.
        template <class T> RAY_HD_INLINE TDual<T> Constant( double n, TDual<T> * )
        {
            TDual<T> d = { (T)n, { (T)0.0, (T)0.0, (T)0.0 } };
            return d;
        }

            // f(a) with derivative f'(a).
        template <class T> RAY_HD_INLINE TDual<T> Chain( const TDual<T> &a, T nValue, T nSlope )
        {
            TDual<T> d = { nValue, { nSlope * a.g[ 0 ], nSlope * a.g[ 1 ], nSlope * a.g[ 2 ] } };
            return d;
        }

        template <class T> RAY_HD_INLINE TDual<T> Add( const TDual<T> &a, const TDual<T> &b )
        {
            TDual<T> d = { a.v + b.v, { a.g[ 0 ] + b.g[ 0 ], a.g[ 1 ] + b.g[ 1 ], a.g[ 2 ] + b.g[ 2 ] } };
            return d;
        }
        template <class T> RAY_HD_INLINE TDual<T> Sub( const TDual<T> &a, const TDual<T> &b )
        {
            TDual<T> d = { a.v - b.v, { a.g[ 0 ] - b.g[ 0 ], a.g[ 1 ] - b.g[ 1 ], a.g[ 2 ] - b.g[ 2 ] } };
            return d;
        }
        template <class T> RAY_HD_INLINE TDual<T> Mul( const TDual<T> &a, const TDual<T> &b )
        {
            TDual<T> d = { a.v * b.v, { ( a.g[ 0 ] * b.v ) + ( a.v * b.g[ 0 ] ), ( a.g[ 1 ] * b.v ) + ( a.v * b.g[ 1 ] ),
                                        ( a.g[ 2 ] * b.v ) + ( a.v * b.g[ 2 ] ) } };
            return d;
        }
        template <class T> RAY_HD_INLINE TDual<T> Div( const TDual<T> &a, const TDual<T> &b )
        {
            T        nB2 = b.v * b.v;
            TDual<T> d = { a.v / b.v, { ( ( a.g[ 0 ] * b.v ) - ( a.v * b.g[ 0 ] ) ) / nB2, ( ( a.g[ 1 ] * b.v ) - ( a.v * b.g[ 1 ] ) ) / nB2,
                                        ( ( a.g[ 2 ] * b.v ) - ( a.v * b.g[ 2 ] ) ) / nB2 } };
            return d;
        }
        template <class T> RAY_HD_INLINE TDual<T> Neg( const TDual<T> &a ) { return Chain( a, -a.v, (T)-1.0 ); }
        template <class T> RAY_HD_INLINE TDual<T> Pow( const TDual<T> &a, const TDual<T> &b )
        {
            T nValue = RayShared::Pow( a.v, b.v );

                // A constant exponent: b a^(b-1), which also works for a <= 0.
            if ( b.g[ 0 ] == (T)0.0 && b.g[ 1 ] == (T)0.0 && b.g[ 2 ] == (T)0.0 )
                return Chain( a, nValue, ( b.v == (T)0.0 ) ? (T)0.0 : b.v * RayShared::Pow( a.v, b.v - (T)1.0 ) );

            T        nLog = Ln( a.v );
            TDual<T> d;

            d.v = nValue;
            for ( int i = 0; i < 3; i++ )
                d.g[ i ] = nValue * ( ( b.g[ i ] * nLog ) + ( b.v * a.g[ i ] / a.v ) );
            return d;
        }
        template <class T> RAY_HD_INLINE TDual<T> Sin( const TDual<T> &a ) { return Chain( a, RayShared::Sin( a.v ), RayShared::Cos( a.v ) ); }
        template <class T> RAY_HD_INLINE TDual<T> Cos( const TDual<T> &a ) { return Chain( a, RayShared::Cos( a.v ), -RayShared::Sin( a.v ) ); }
        template <class T> RAY_HD_INLINE TDual<T> Tan( const TDual<T> &a )
        {
            T c = RayShared::Cos( a.v );
            return Chain( a, RayShared::Tan( a.v ), (T)1.0 / ( c * c ) );
        }
        template <class T> RAY_HD_INLINE TDual<T> Asin( const TDual<T> &a )
        {
            return Chain( a, RayShared::Asin( a.v ), (T)1.0 / RayShared::Sqrt( (T)1.0 - ( a.v * a.v ) ) );
        }
        template <class T> RAY_HD_INLINE TDual<T> Acos( const TDual<T> &a )
        {
            return Chain( a, RayShared::Acos( a.v ), (T)-1.0 / RayShared::Sqrt( (T)1.0 - ( a.v * a.v ) ) );
        }
        template <class T> RAY_HD_INLINE TDual<T> Atan1( const TDual<T> &a ) { return Chain( a, Atan( a.v ), (T)1.0 / ( (T)1.0 + ( a.v * a.v ) ) ); }
        template <class T> RAY_HD_INLINE TDual<T> Atan2( const TDual<T> &y, const TDual<T> &x )
        {
            T        nR2 = ( x.v * x.v ) + ( y.v * y.v );
            TDual<T> d;

            d.v = RayShared::Atan2( y.v, x.v );
            for ( int i = 0; i < 3; i++ )
                d.g[ i ] = ( nR2 > (T)0.0 ) ? ( ( x.v * y.g[ i ] ) - ( y.v * x.g[ i ] ) ) / nR2 : (T)0.0;
            return d;
        }
        template <class T> RAY_HD_INLINE TDual<T> Sqrt( const TDual<T> &a )
        {
            T s = RayShared::Sqrt( a.v );
            return Chain( a, s, ( s > (T)0.0 ) ? (T)0.5 / s : (T)0.0 );
        }
        template <class T> RAY_HD_INLINE TDual<T> Abs( const TDual<T> &a ) { return Chain( a, RayShared::Abs( a.v ), ( a.v < (T)0.0 ) ? (T)-1.0 : (T)1.0 ); }
        template <class T> RAY_HD_INLINE TDual<T> Exp( const TDual<T> &a )
        {
            T e = RayShared::Exp( a.v );
            return Chain( a, e, e );
        }
        template <class T> RAY_HD_INLINE TDual<T> Log( const TDual<T> &a ) { return Chain( a, Ln( a.v ), (T)1.0 / a.v ); }
        template <class T> RAY_HD_INLINE TDual<T> Floor( const TDual<T> &a ) { return Chain( a, RayShared::Floor( a.v ), (T)0.0 ); }
        template <class T> RAY_HD_INLINE TDual<T> Min( const TDual<T> &a, const TDual<T> &b ) { return ( b.v < a.v ) ? b : a; }
        template <class T> RAY_HD_INLINE TDual<T> Max( const TDual<T> &a, const TDual<T> &b ) { return ( b.v > a.v ) ? b : a; }

        template <class V> RAY_HD_INLINE V Clamp( const V &x, const V &lo, const V &hi ) { return Min( Max( x, lo ), hi ); }

        template <class V> RAY_HD_INLINE V Mix( const V &a, const V &b, const V &t ) { return Add( a, Mul( Sub( b, a ), t ) ); }

        template <class V> RAY_HD_INLINE V Smoothstep( const V &e0, const V &e1, const V &x )
        {
            V t = Clamp( Div( Sub( x, e0 ), Sub( e1, e0 ) ), Constant( 0.0, (V *)0 ), Constant( 1.0, (V *)0 ) );

            return Mul( Mul( t, t ), Sub( Constant( 3.0, (V *)0 ), Mul( Constant( 2.0, (V *)0 ), t ) ) );
        }
    }

        /// Runs a program on a stack of V (a scalar, or TDual for slopes).
    template <class V>
    RAY_HD_INLINE V ExprRun( const SExprOp *pProgram, int nOps, const V &x, const V &y, const V &z )
    {
        using namespace Expr;

        V   aoStack[ EXPR_MAX_DEPTH ];
        int nTop = 0;

        for ( int n = 0; n < nOps; n++ )
        {
            const SExprOp &oOp = pProgram[ n ];

            switch ( oOp.nCode )
            {
                case EXPR_CONST:  aoStack[ nTop++ ] = Constant( oOp.nValue, (V *)0 ); break;
                case EXPR_X:      aoStack[ nTop++ ] = x; break;
                case EXPR_Y:      aoStack[ nTop++ ] = y; break;
                case EXPR_Z:      aoStack[ nTop++ ] = z; break;
                case EXPR_NEG:    aoStack[ nTop - 1 ] = Neg( aoStack[ nTop - 1 ] ); break;
                case EXPR_ADD:    nTop--; aoStack[ nTop - 1 ] = Add( aoStack[ nTop - 1 ], aoStack[ nTop ] ); break;
                case EXPR_SUB:    nTop--; aoStack[ nTop - 1 ] = Sub( aoStack[ nTop - 1 ], aoStack[ nTop ] ); break;
                case EXPR_MUL:    nTop--; aoStack[ nTop - 1 ] = Mul( aoStack[ nTop - 1 ], aoStack[ nTop ] ); break;
                case EXPR_DIV:    nTop--; aoStack[ nTop - 1 ] = Div( aoStack[ nTop - 1 ], aoStack[ nTop ] ); break;
                case EXPR_POW:    nTop--; aoStack[ nTop - 1 ] = Pow( aoStack[ nTop - 1 ], aoStack[ nTop ] ); break;
                case EXPR_ATAN2:  nTop--; aoStack[ nTop - 1 ] = Atan2( aoStack[ nTop - 1 ], aoStack[ nTop ] ); break;
                case EXPR_MIN:    nTop--; aoStack[ nTop - 1 ] = Min( aoStack[ nTop - 1 ], aoStack[ nTop ] ); break;
                case EXPR_MAX:    nTop--; aoStack[ nTop - 1 ] = Max( aoStack[ nTop - 1 ], aoStack[ nTop ] ); break;
                case EXPR_SIN:    aoStack[ nTop - 1 ] = Sin( aoStack[ nTop - 1 ] ); break;
                case EXPR_COS:    aoStack[ nTop - 1 ] = Cos( aoStack[ nTop - 1 ] ); break;
                case EXPR_TAN:    aoStack[ nTop - 1 ] = Tan( aoStack[ nTop - 1 ] ); break;
                case EXPR_ASIN:   aoStack[ nTop - 1 ] = Asin( aoStack[ nTop - 1 ] ); break;
                case EXPR_ACOS:   aoStack[ nTop - 1 ] = Acos( aoStack[ nTop - 1 ] ); break;
                case EXPR_ATAN:   aoStack[ nTop - 1 ] = Atan1( aoStack[ nTop - 1 ] ); break;
                case EXPR_SQRT:   aoStack[ nTop - 1 ] = Sqrt( aoStack[ nTop - 1 ] ); break;
                case EXPR_ABS:    aoStack[ nTop - 1 ] = Abs( aoStack[ nTop - 1 ] ); break;
                case EXPR_EXP:    aoStack[ nTop - 1 ] = Exp( aoStack[ nTop - 1 ] ); break;
                case EXPR_LOG:    aoStack[ nTop - 1 ] = Log( aoStack[ nTop - 1 ] ); break;
                case EXPR_FLOOR:  aoStack[ nTop - 1 ] = Floor( aoStack[ nTop - 1 ] ); break;
                case EXPR_CLAMP:
                    nTop -= 2;
                    aoStack[ nTop - 1 ] = Clamp( aoStack[ nTop - 1 ], aoStack[ nTop ], aoStack[ nTop + 1 ] );
                    break;
                case EXPR_MIX:
                    nTop -= 2;
                    aoStack[ nTop - 1 ] = Mix( aoStack[ nTop - 1 ], aoStack[ nTop ], aoStack[ nTop + 1 ] );
                    break;
                case EXPR_SMOOTHSTEP:
                    nTop -= 2;
                    aoStack[ nTop - 1 ] = Smoothstep( aoStack[ nTop - 1 ], aoStack[ nTop ], aoStack[ nTop + 1 ] );
                    break;
            }
        }
        return aoStack[ 0 ];
    }

        /// The value and, in anGradient, the slope along x, y and z.
    template <class T>
    RAY_HD_INLINE T ExprGradient( const SExprOp *pProgram, int nOps, T x, T y, T z, T anGradient[ 3 ] )
    {
        TDual<T> dx = { x, { (T)1.0, (T)0.0, (T)0.0 } };
        TDual<T> dy = { y, { (T)0.0, (T)1.0, (T)0.0 } };
        TDual<T> dz = { z, { (T)0.0, (T)0.0, (T)1.0 } };
        TDual<T> d = ExprRun( pProgram, nOps, dx, dy, dz );

        for ( int i = 0; i < 3; i++ )
            anGradient[ i ] = d.g[ i ];
        return d.v;
    }
}

#endif // RAY_SHARED_EXPRESSION_H
