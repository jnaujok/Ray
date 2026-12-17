/*************************************************************************
*   CExpression                                                          *
*                                                                        *
*   A formula in x, y and z. See Expression.h.                           *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Expression.h"

#include <math.h>
#include <stdlib.h>


namespace
{
        // The operations, as the shared stack machine numbers them.
    enum EOp
    {
        OP_CONST = RayShared::EXPR_CONST,
        OP_X = RayShared::EXPR_X,
        OP_Y = RayShared::EXPR_Y,
        OP_Z = RayShared::EXPR_Z,
        OP_NEG = RayShared::EXPR_NEG,
        OP_ADD = RayShared::EXPR_ADD,
        OP_SUB = RayShared::EXPR_SUB,
        OP_MUL = RayShared::EXPR_MUL,
        OP_DIV = RayShared::EXPR_DIV,
        OP_POW = RayShared::EXPR_POW,
        OP_SIN = RayShared::EXPR_SIN,
        OP_COS = RayShared::EXPR_COS,
        OP_TAN = RayShared::EXPR_TAN,
        OP_ASIN = RayShared::EXPR_ASIN,
        OP_ACOS = RayShared::EXPR_ACOS,
        OP_ATAN = RayShared::EXPR_ATAN,
        OP_ATAN2 = RayShared::EXPR_ATAN2,
        OP_SQRT = RayShared::EXPR_SQRT,
        OP_ABS = RayShared::EXPR_ABS,
        OP_EXP = RayShared::EXPR_EXP,
        OP_LOG = RayShared::EXPR_LOG,
        OP_MIN = RayShared::EXPR_MIN,
        OP_MAX = RayShared::EXPR_MAX,
        OP_FLOOR = RayShared::EXPR_FLOOR,
        OP_CLAMP = RayShared::EXPR_CLAMP,
        OP_MIX = RayShared::EXPR_MIX,
        OP_SMOOTHSTEP = RayShared::EXPR_SMOOTHSTEP
    };

    struct SFunction
    {
        const char         *strName;
        int                 nOp;
        int                 nArguments;
    };

    const SFunction s_aoFunctions[] =
    {
        { "sin", OP_SIN, 1 }, { "cos", OP_COS, 1 }, { "tan", OP_TAN, 1 }, { "asin", OP_ASIN, 1 },
        { "acos", OP_ACOS, 1 }, { "atan", OP_ATAN, 1 }, { "atan2", OP_ATAN2, 2 }, { "sqrt", OP_SQRT, 1 },
        { "abs", OP_ABS, 1 }, { "exp", OP_EXP, 1 }, { "log", OP_LOG, 1 }, { "pow", OP_POW, 2 },
        { "min", OP_MIN, 2 }, { "max", OP_MAX, 2 }, { "floor", OP_FLOOR, 1 }, { "clamp", OP_CLAMP, 3 },
        { "mix", OP_MIX, 3 }, { "smoothstep", OP_SMOOTHSTEP, 3 }
    };

    const SFunction *FindFunction( const std::string &strName )
    {
        for ( size_t n = 0; n < sizeof( s_aoFunctions ) / sizeof( s_aoFunctions[ 0 ] ); n++ )
        {
            if ( strName == s_aoFunctions[ n ].strName )
                return &s_aoFunctions[ n ];
        }
        return NULL;
    }

        // How each op changes the stack's depth.
    int DepthChange( int nOp )
    {
        switch ( nOp )
        {
            case OP_CONST: case OP_X: case OP_Y: case OP_Z:
                return 1;
            case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_POW: case OP_ATAN2: case OP_MIN: case OP_MAX:
                return -1;
            case OP_CLAMP: case OP_MIX: case OP_SMOOTHSTEP:
                return -2;
            default:
                return 0;
        }
    }

        // A recursive-descent parser that writes the program as it goes, in
        // the order a stack machine runs it.
    class CParser
    {
        public:
            CParser( const std::string &strText, const std::map<std::string, double> &aoParameters,
                     std::vector<CExpression::SOp> &aoProgram ) :
                m_strText( strText ), m_aoParameters( aoParameters ), m_aoProgram( aoProgram ), m_nAt( 0 ) {}

            bool Parse( std::string &strError )
            {
                if ( ! Sum() )
                {
                    strError = m_strError;
                    return false;
                }
                Space();
                if ( m_nAt < m_strText.size() )
                {
                    strError = Where( m_nAt ) + "unexpected \"" + m_strText.substr( m_nAt, 1 ) + "\"";
                    return false;
                }
                return true;
            }

        private:
            const std::string                       &m_strText;
            const std::map<std::string, double>     &m_aoParameters;
            std::vector<CExpression::SOp>           &m_aoProgram;
            size_t                                  m_nAt;
            std::string                             m_strError;

            std::string Where( size_t nAt )
            {
                char achColumn[ 32 ];

                snprintf( achColumn, sizeof( achColumn ), "column %d: ", (int)nAt + 1 );
                return achColumn;
            }

            bool Fail( size_t nAt, const std::string &strWhat )
            {
                if ( m_strError.empty() )
                    m_strError = Where( nAt ) + strWhat;
                return false;
            }

            void Emit( int nOp, double nValue = 0.0 )
            {
                CExpression::SOp oOp;

                oOp.nCode = nOp;
                oOp.nValue = nValue;
                m_aoProgram.push_back( oOp );
            }

            void Space( void )
            {
                while ( m_nAt < m_strText.size() && ( m_strText[ m_nAt ] == ' ' || m_strText[ m_nAt ] == '\t' ||
                                                      m_strText[ m_nAt ] == '\n' || m_strText[ m_nAt ] == '\r' ) )
                    m_nAt++;
            }

            bool Next( char ch )
            {
                Space();
                if ( m_nAt < m_strText.size() && m_strText[ m_nAt ] == ch )
                {
                    m_nAt++;
                    return true;
                }
                return false;
            }

                // sum := product { ( + | - ) product }
            bool Sum( void )
            {
                if ( ! Product() )
                    return false;
                for ( ;; )
                {
                    if ( Next( '+' ) )
                    {
                        if ( ! Product() )
                            return false;
                        Emit( OP_ADD );
                    }
                    else if ( Next( '-' ) )
                    {
                        if ( ! Product() )
                            return false;
                        Emit( OP_SUB );
                    }
                    else
                        return true;
                }
            }

                // product := unary { ( * | / ) unary }
            bool Product( void )
            {
                if ( ! Unary() )
                    return false;
                for ( ;; )
                {
                    if ( Next( '*' ) )
                    {
                        if ( ! Unary() )
                            return false;
                        Emit( OP_MUL );
                    }
                    else if ( Next( '/' ) )
                    {
                        if ( ! Unary() )
                            return false;
                        Emit( OP_DIV );
                    }
                    else
                        return true;
                }
            }

                // unary := ( - | + ) unary | power
            bool Unary( void )
            {
                if ( Next( '-' ) )
                {
                    if ( ! Unary() )
                        return false;
                    Emit( OP_NEG );
                    return true;
                }
                if ( Next( '+' ) )
                    return Unary();
                return Power();
            }

                // power := atom [ ^ unary ], so 2^-1 and 2^3^2 (= 2^9) work.
            bool Power( void )
            {
                if ( ! Atom() )
                    return false;
                if ( Next( '^' ) )
                {
                    if ( ! Unary() )
                        return false;
                    Emit( OP_POW );
                }
                return true;
            }

                // atom := number | name | function ( arguments ) | ( sum )
            bool Atom( void )
            {
                Space();
                if ( m_nAt >= m_strText.size() )
                    return Fail( m_nAt, "the formula ends too soon" );

                char ch = m_strText[ m_nAt ];

                if ( ch == '(' )
                {
                    size_t nOpen = m_nAt++;

                    if ( ! Sum() )
                        return false;
                    if ( ! Next( ')' ) )
                        return Fail( nOpen, "this \"(\" isn't closed" );
                    return true;
                }
                if ( ( ch >= '0' && ch <= '9' ) || ch == '.' )
                {
                    const char *pStart = m_strText.c_str() + m_nAt;
                    char       *pEnd = NULL;
                    double      nValue = strtod( pStart, &pEnd );

                    if ( pEnd == pStart )
                        return Fail( m_nAt, "a number is expected" );
                    m_nAt += pEnd - pStart;
                    Emit( OP_CONST, nValue );
                    return true;
                }
                if ( ( ch >= 'a' && ch <= 'z' ) || ( ch >= 'A' && ch <= 'Z' ) || ch == '_' )
                {
                    size_t nStart = m_nAt;

                    while ( m_nAt < m_strText.size() &&
                            ( ( m_strText[ m_nAt ] >= 'a' && m_strText[ m_nAt ] <= 'z' ) ||
                              ( m_strText[ m_nAt ] >= 'A' && m_strText[ m_nAt ] <= 'Z' ) ||
                              ( m_strText[ m_nAt ] >= '0' && m_strText[ m_nAt ] <= '9' ) || m_strText[ m_nAt ] == '_' ) )
                        m_nAt++;

                    std::string strName = m_strText.substr( nStart, m_nAt - nStart );
                    const SFunction *pFunction = FindFunction( strName );

                    if ( pFunction )
                    {
                        if ( ! Next( '(' ) )
                            return Fail( nStart, strName + " needs its arguments in parentheses" );
                        for ( int n = 0; n < pFunction->nArguments; n++ )
                        {
                            if ( n > 0 && ! Next( ',' ) )
                            {
                                char achCount[ 64 ];

                                snprintf( achCount, sizeof( achCount ), " takes %d arguments", pFunction->nArguments );
                                return Fail( nStart, strName + achCount );
                            }
                            if ( ! Sum() )
                                return false;
                        }
                        if ( ! Next( ')' ) )
                        {
                            char achCount[ 64 ];

                            snprintf( achCount, sizeof( achCount ), " takes %d argument%s", pFunction->nArguments,
                                      ( pFunction->nArguments == 1 ) ? "" : "s" );
                            return Fail( nStart, strName + achCount );
                        }
                        Emit( pFunction->nOp );
                        return true;
                    }
                    if ( strName == "x" )
                        Emit( OP_X );
                    else if ( strName == "y" )
                        Emit( OP_Y );
                    else if ( strName == "z" )
                        Emit( OP_Z );
                    else if ( strName == "pi" )
                        Emit( OP_CONST, 3.14159265358979323846 );
                    else if ( strName == "e" )
                        Emit( OP_CONST, 2.71828182845904523536 );
                    else
                    {
                        std::map<std::string, double>::const_iterator it = m_aoParameters.find( strName );

                        if ( it == m_aoParameters.end() )
                            return Fail( nStart, "unknown name \"" + strName + "\"" );
                        Emit( OP_CONST, it->second );
                    }
                    return true;
                }
                return Fail( m_nAt, "unexpected \"" + m_strText.substr( m_nAt, 1 ) + "\"" );
            }
    };

}

CExpression::CExpression( void )
{
}

bool CExpression::IsReserved( const std::string &strName )
{
    return strName == "x" || strName == "y" || strName == "z" || strName == "pi" || strName == "e" || FindFunction( strName ) != NULL;
}

bool CExpression::Compile( const std::string &strText, const std::map<std::string, double> &aoParameters, std::string &strError )
{
    std::vector<SOp> aoProgram;
    CParser          oParser( strText, aoParameters, aoProgram );

    m_aoProgram.clear();
    if ( ! oParser.Parse( strError ) )
        return false;

        // The stack's depth, which the evaluator's fixed stack must hold.
    int nDepth = 0;

    for ( size_t n = 0; n < aoProgram.size(); n++ )
    {
        nDepth += DepthChange( aoProgram[ n ].nCode );
        if ( nDepth > MAX_DEPTH )
        {
            strError = "column 1: the formula nests too deeply";
            return false;
        }
    }
    m_aoProgram = aoProgram;
    return true;
}

double CExpression::Value( double x, double y, double z ) const
{
    if ( m_aoProgram.empty() )
        return 0.0;
    return RayShared::ExprRun<double>( &m_aoProgram[ 0 ], (int)m_aoProgram.size(), x, y, z );
}

double CExpression::Gradient( double x, double y, double z, double anGradient[ 3 ] ) const
{
    if ( m_aoProgram.empty() )
    {
        anGradient[ 0 ] = anGradient[ 1 ] = anGradient[ 2 ] = 0.0;
        return 0.0;
    }

    return RayShared::ExprGradient<double>( &m_aoProgram[ 0 ], (int)m_aoProgram.size(), x, y, z, anGradient );
}
