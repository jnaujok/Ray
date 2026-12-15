/**
 *  LensKernel.inl
 *
 *  Rays from the film traced out through a lens, SLanes::N at a time
 *  (2026-alpha-0.37.1). Included by one source file a lane width, each
 *  compiled for its instruction set, inside a namespace of its own.
 *
 *  Each lane makes exactly the operations CLens::Meet and CLens::Step make
 *  for a ray from the film (refracted, not reflected), in their order: the
 *  same subtractions, products and sums, the same square roots and
 *  divisions, and the same comparisons, NaN and all. A lane that fails a
 *  test is dropped (its numbers are worked out on, unused), so the rays
 *  that get through come out bit for bit as Trace leaves them.
 */

namespace
{
    typedef SLanes L;
    typedef L::V   V;
    typedef L::M   M;

        // One surface for a set of lanes; clears lanes from oAlive that
        // miss it, are blocked by it or are totally reflected at it.
    inline void Surface( const RayLensPlan::SSurface &oS, V &oOX, V &oOY, V &oOZ, V &oDX, V &oDY, V &oDZ, M &oAlive )
    {
        const V oZero = L::Set( 0.0 );
        const V oEpsilon = L::Set( RayLensPlan::EPSILON );
        V       oHX, oHY, oHZ, oNX, oNY, oNZ;
        M       oFound;

        if ( oS.nKind == RayLensPlan::KIND_FLAT )
        {
            V oT = L::Div( L::Sub( L::Set( oS.nVertex ), oOZ ), oDZ );

                // Fails where the direction's z is 0 or t <= epsilon.
            oFound = L::AndNot( L::AndNot( L::All(), L::Eq( oDZ, oZero ) ), L::Le( oT, oEpsilon ) );
            oHX = L::Add( oOX, L::Mul( oT, oDX ) );
            oHY = L::Add( oOY, L::Mul( oT, oDY ) );
            oHZ = L::Add( oOZ, L::Mul( oT, oDZ ) );
            oNX = oZero;
            oNY = oZero;
            oNZ = L::Set( -1.0 );
        }
        else if ( oS.nKind == RayLensPlan::KIND_SPHERE )
        {
            const V oCZ = L::Set( oS.nCenterZ );
            const V oR = L::Set( oS.nRadius );
            V       oFX = L::Sub( oOX, oZero );
            V       oFY = L::Sub( oOY, oZero );
            V       oFZ = L::Sub( oOZ, oCZ );
            V       oB = L::Add( L::Add( L::Mul( oFX, oDX ), L::Mul( oFY, oDY ) ), L::Mul( oFZ, oDZ ) );
            V       oC = L::Sub( L::Add( L::Add( L::Mul( oFX, oFX ), L::Mul( oFY, oFY ) ), L::Mul( oFZ, oFZ ) ), L::Set( oS.nRadius2 ) );
            V       oDisc = L::Sub( L::Mul( oB, oB ), oC );
            M       oReal = L::AndNot( L::All(), L::Lt( oDisc, oZero ) );
            V       oRoot = L::Sqrt( oDisc );
            V       oMinusB = L::Neg( oB );
            V       oT0 = L::Sub( oMinusB, oRoot );
            V       oT1 = L::Add( oMinusB, oRoot );
            V       oH0X = L::Add( oOX, L::Mul( oT0, oDX ) );
            V       oH0Y = L::Add( oOY, L::Mul( oT0, oDY ) );
            V       oH0Z = L::Add( oOZ, L::Mul( oT0, oDZ ) );
            V       oH1X = L::Add( oOX, L::Mul( oT1, oDX ) );
            V       oH1Y = L::Add( oOY, L::Mul( oT1, oDY ) );
            V       oH1Z = L::Add( oOZ, L::Mul( oT1, oDZ ) );
            M       oFirst = L::AndNot( L::Lt( L::Mul( L::Sub( oH0Z, oCZ ), oR ), oZero ), L::Le( oT0, oEpsilon ) );
            M       oSecond = L::AndNot( L::Lt( L::Mul( L::Sub( oH1Z, oCZ ), oR ), oZero ), L::Le( oT1, oEpsilon ) );

            oFound = L::And( oReal, L::Or( oFirst, oSecond ) );
            oHX = L::Blend( oFirst, oH1X, oH0X );
            oHY = L::Blend( oFirst, oH1Y, oH0Y );
            oHZ = L::Blend( oFirst, oH1Z, oH0Z );
            oNX = L::Div( L::Sub( oHX, oZero ), oR );
            oNY = L::Div( L::Sub( oHY, oZero ), oR );
            oNZ = L::Div( L::Sub( oHZ, oCZ ), oR );
        }
        else
        {
                // A cylinder: its circle in the x-z (or y-z) plane.
            const bool bAcrossX = ( oS.nKind == RayLensPlan::KIND_CYLINDER_X );
            const V oCZ = L::Set( oS.nCenterZ );
            const V oR = L::Set( oS.nRadius );
            V       oU = bAcrossX ? oOX : oOY;
            V       oDU = bAcrossX ? oDX : oDY;
            V       oFZ = L::Sub( oOZ, oCZ );
            V       oA = L::Add( L::Mul( oDU, oDU ), L::Mul( oDZ, oDZ ) );
            V       oB = L::Add( L::Mul( oU, oDU ), L::Mul( oFZ, oDZ ) );
            V       oC = L::Sub( L::Add( L::Mul( oU, oU ), L::Mul( oFZ, oFZ ) ), L::Set( oS.nRadius2 ) );
            V       oDisc = L::Sub( L::Mul( oB, oB ), L::Mul( oA, oC ) );
            M       oReal = L::AndNot( L::AndNot( L::All(), L::Le( oA, oZero ) ), L::Lt( oDisc, oZero ) );
            V       oRoot = L::Sqrt( oDisc );
            V       oMinusB = L::Neg( oB );
            V       oT0 = L::Div( L::Sub( oMinusB, oRoot ), oA );
            V       oT1 = L::Div( L::Add( oMinusB, oRoot ), oA );
            V       oH0X = L::Add( oOX, L::Mul( oT0, oDX ) );
            V       oH0Y = L::Add( oOY, L::Mul( oT0, oDY ) );
            V       oH0Z = L::Add( oOZ, L::Mul( oT0, oDZ ) );
            V       oH1X = L::Add( oOX, L::Mul( oT1, oDX ) );
            V       oH1Y = L::Add( oOY, L::Mul( oT1, oDY ) );
            V       oH1Z = L::Add( oOZ, L::Mul( oT1, oDZ ) );
            M       oFirst = L::AndNot( L::Lt( L::Mul( L::Sub( oH0Z, oCZ ), oR ), oZero ), L::Le( oT0, oEpsilon ) );
            M       oSecond = L::AndNot( L::Lt( L::Mul( L::Sub( oH1Z, oCZ ), oR ), oZero ), L::Le( oT1, oEpsilon ) );

            oFound = L::And( oReal, L::Or( oFirst, oSecond ) );
            oHX = L::Blend( oFirst, oH1X, oH0X );
            oHY = L::Blend( oFirst, oH1Y, oH0Y );
            oHZ = L::Blend( oFirst, oH1Z, oH0Z );
            if ( bAcrossX )
            {
                oNX = L::Div( oHX, oR );
                oNY = oZero;
            }
            else
            {
                oNX = oZero;
                oNY = L::Div( oHY, oR );
            }
            oNZ = L::Div( L::Sub( oHZ, oCZ ), oR );
        }
        oAlive = L::And( oAlive, oFound );

            // Past the surface's edge, or the stop's round opening.
        V oReach = L::Add( L::Mul( oHX, oHX ), L::Mul( oHY, oHY ) );

        oAlive = L::AndNot( oAlive, L::Gt( oReach, L::Set( oS.nLimit2 ) ) );

            // Snell's law, the normal turned against the ray.
        V oCosIn = L::Neg( L::Add( L::Add( L::Mul( oNX, oDX ), L::Mul( oNY, oDY ) ), L::Mul( oNZ, oDZ ) ) );
        M oFlip = L::Lt( oCosIn, oZero );

        oNX = L::Blend( oFlip, oNX, L::Neg( oNX ) );
        oNY = L::Blend( oFlip, oNY, L::Neg( oNY ) );
        oNZ = L::Blend( oFlip, oNZ, L::Neg( oNZ ) );
        oCosIn = L::Blend( oFlip, oCosIn, L::Neg( oCosIn ) );

        const V oEta = L::Set( oS.nEta );
        const V oOne = L::Set( 1.0 );
        V       oSin2Out = L::Mul( L::Mul( oEta, oEta ), L::Sub( oOne, L::Mul( oCosIn, oCosIn ) ) );

        oAlive = L::AndNot( oAlive, L::Gt( oSin2Out, oOne ) );

        V oCosOut = L::Sqrt( L::Sub( oOne, oSin2Out ) );
        V oBend = L::Sub( L::Mul( oEta, oCosIn ), oCosOut );
        V oDX2 = L::Add( L::Mul( oEta, oDX ), L::Mul( oBend, oNX ) );
        V oDY2 = L::Add( L::Mul( oEta, oDY ), L::Mul( oBend, oNY ) );
        V oDZ2 = L::Add( L::Mul( oEta, oDZ ), L::Mul( oBend, oNZ ) );
        V oLength = L::Sqrt( L::Add( L::Add( L::Mul( oDX2, oDX2 ), L::Mul( oDY2, oDY2 ) ), L::Mul( oDZ2, oDZ2 ) ) );
        M oLong = L::Gt( oLength, oZero );

        oDX = L::Blend( oLong, oDX2, L::Div( oDX2, oLength ) );
        oDY = L::Blend( oLong, oDY2, L::Div( oDY2, oLength ) );
        oDZ = L::Blend( oLong, oDZ2, L::Div( oDZ2, oLength ) );
        oOX = oHX;
        oOY = oHY;
        oOZ = oHZ;
    }
}

void TraceMany( const RayLensPlan::SPlan &oPlan, int nRays, double *anOX, double *anOY, double *anOZ,
                double *anDX, double *anDY, double *anDZ, unsigned char *abPassed )
{
    for ( int nFirst = 0; nFirst < nRays; nFirst += L::N )
    {
        int     nHere = ( nRays - nFirst < L::N ) ? ( nRays - nFirst ) : L::N;
        double  aanIn[ 6 ][ L::N ];
        double *apnArrays[ 6 ] = { anOX, anOY, anOZ, anDX, anDY, anDZ };

            // The last few rays are padded with copies of the last ray.
        for ( int nArray = 0; nArray < 6; nArray++ )
        {
            for ( int nLane = 0; nLane < L::N; nLane++ )
                aanIn[ nArray ][ nLane ] = apnArrays[ nArray ][ nFirst + ( ( nLane < nHere ) ? nLane : nHere - 1 ) ];
        }

        V oOX = L::Load( aanIn[ 0 ] );
        V oOY = L::Load( aanIn[ 1 ] );
        V oOZ = L::Load( aanIn[ 2 ] );
        V oDX = L::Load( aanIn[ 3 ] );
        V oDY = L::Load( aanIn[ 4 ] );
        V oDZ = L::Load( aanIn[ 5 ] );
        M oAlive = L::All();

        for ( int nSurface = 0; nSurface < oPlan.nSurfaces && L::Bits( oAlive ) != 0; nSurface++ )
            Surface( oPlan.pSurfaces[ nSurface ], oOX, oOY, oOZ, oDX, oDY, oDZ, oAlive );

        L::Store( aanIn[ 0 ], oOX );
        L::Store( aanIn[ 1 ], oOY );
        L::Store( aanIn[ 2 ], oOZ );
        L::Store( aanIn[ 3 ], oDX );
        L::Store( aanIn[ 4 ], oDY );
        L::Store( aanIn[ 5 ], oDZ );

        int nBits = L::Bits( oAlive );

        for ( int nLane = 0; nLane < nHere; nLane++ )
        {
            abPassed[ nFirst + nLane ] = (unsigned char)( ( nBits >> nLane ) & 1 );
            for ( int nArray = 0; nArray < 6; nArray++ )
                apnArrays[ nArray ][ nFirst + nLane ] = aanIn[ nArray ][ nLane ];
        }
    }
}
