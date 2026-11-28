/*
 * CharaDoku - C Sudoku Solver
 * Demonstrates recursive backtracking for the PSPL coursework.
 * Board values: 1-9 are filled cells; 0 represents an empty cell.
 */
#include <stdio.h>

#define SIZE 9

// Prints formatted 9x9 board to standard output with dividing subgrid lines.
void printBoard(int board[SIZE][SIZE])
{
    int row, col;
    for (row = 0; row < SIZE; row++)
    {
        if (row % 3 == 0 && row != 0)
        {
            printf("------+-------+------\n");
        }
        for (col = 0; col < SIZE; col++)
        {
            if (col % 3 == 0 && col != 0)
            {
                printf("| ");
            }
            if (board[row][col] == 0)
            {
                printf(". ");
            }
            else
            {
                printf("%d ", board[row][col]);
            }
        }
        printf("\n");
    }
}

// Verifies whether number satisfies row, column, and 3x3 subgrid constraints.
int isSafe(int board[SIZE][SIZE], int row, int col, int number)
{
    int i, boxRow, boxCol;

    /* Check whether number already exists in the selected row or column. */
    for (i = 0; i < SIZE; i++)
    {
        if (board[row][i] == number || board[i][col] == number)
        {
            return 0;
        }
    }

    /* Find the top-left corner of the cell's 3 x 3 box. */
    boxRow = (row / 3) * 3;
    boxCol = (col / 3) * 3;

    for (i = 0; i < 3; i++)
    {
        int j;
        for (j = 0; j < 3; j++)
        {
            if (board[boxRow + i][boxCol + j] == number)
            {
                return 0;
            }
        }
    }
    return 1;
}

// Solves the board using recursive backtracking, undoing invalid candidate choices.
int solveSudoku(int board[SIZE][SIZE])
{
    int row, col, number;

    /* Find the next empty cell. */
    for (row = 0; row < SIZE; row++)
    {
        for (col = 0; col < SIZE; col++)
        {
            if (board[row][col] == 0)
            {
                /* Try every possible number from 1 through 9. */
                for (number = 1; number <= 9; number++)
                {
                    if (isSafe(board, row, col, number))
                    {
                        board[row][col] = number;

                        /* Recursively solve the remaining empty cells. */
                        if (solveSudoku(board))
                        {
                            return 1;
                        }

                        /* Backtrack: undo this choice if it leads to a dead end. */
                        board[row][col] = 0;
                    }
                }
                return 0;
            }
        }
    }
    return 1; /* No empty cells remain, so the board is solved. */
}

// Entry point: defines sample puzzle, displays before and after states, and runs solver.
int main(void)
{
    int board[SIZE][SIZE] = {
        {5, 3, 0, 0, 7, 0, 0, 0, 0},
        {6, 0, 0, 1, 9, 5, 0, 0, 0},
        {0, 9, 8, 0, 0, 0, 0, 6, 0},
        {8, 0, 0, 0, 6, 0, 0, 0, 3},
        {4, 0, 0, 8, 0, 3, 0, 0, 1},
        {7, 0, 0, 0, 2, 0, 0, 0, 6},
        {0, 6, 0, 0, 0, 0, 2, 8, 0},
        {0, 0, 0, 4, 1, 9, 0, 0, 5},
        {0, 0, 0, 0, 8, 0, 0, 7, 9}};

    printf("CHARADOKU - C BACKTRACKING SOLVER\n\n");
    printf("Puzzle before solving:\n");
    printBoard(board);

    if (solveSudoku(board))
    {
        printf("\nSolved Sudoku board:\n");
        printBoard(board);
    }
    else
    {
        printf("\nNo solution exists for this puzzle.\n");
    }

    return 0;
}
