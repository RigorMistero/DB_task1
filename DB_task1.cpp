#include <iostream>
#include <string>
#include <vector>
#include "sqlite3.h"
#include <stdexcept>

class TransactionBase {
private:
    sqlite3* db;

public:
    TransactionBase(sqlite3* database) : db(database) {}


    void exec(const std::string& sql) 
    {
        char* errMsg = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &errMsg) != SQLITE_OK) 
        {
            std::string error = errMsg;
            sqlite3_free(errMsg);
            throw std::runtime_error("SQL error: " + error);
        }
    }

    
    std::vector<std::vector<std::string>> query(const std::string& sql) 
    {
        std::vector<std::vector<std::string>> results;
        char* errMsg = nullptr;

        auto callback = [](void* data, int argc, char** argv, char** azColName) -> int 
            {
            auto* rows = static_cast<std::vector<std::vector<std::string>>*>(data);
            std::vector<std::string> row;
            for (int i = 0; i < argc; i++) 
            {
                row.push_back(argv[i] ? argv[i] : "NULL");
            }
            rows->push_back(row);
            return 0;
            };

        if (sqlite3_exec(db, sql.c_str(), callback, &results, &errMsg) != SQLITE_OK) 
        {
            std::string error = errMsg;
            sqlite3_free(errMsg);
            throw std::runtime_error("Query error: " + error);
        }

        return results;
    }
};


class ClientManager 
{
private:
    sqlite3* db;
    TransactionBase transaction;


    std::string escapeString(const std::string& str) 
    {
        std::string result;
        for (char c : str) 
        {
            if (c == '\'') 
            {
                result += "''";
            }
            else 
            {
                result += c;
            }
        }
        return result;
    }

public:
    ClientManager(const std::string& dbFile = "clients.db") : db(nullptr), transaction(db) 
    {
        if (sqlite3_open(dbFile.c_str(), &db) != SQLITE_OK) 
        {
            throw std::runtime_error("Cannot open database: " + std::string(sqlite3_errmsg(db)));
        }
        
        transaction = TransactionBase(db);
        createTables();
    }

    ~ClientManager() 
    {
        if (db) 
        {
            sqlite3_close(db);
        }
    }

   
    void createTables() 
    {
    
        std::string sqlCreateClients =
            "CREATE TABLE IF NOT EXISTS clients ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "first_name TEXT NOT NULL,"
            "last_name TEXT NOT NULL,"
            "email TEXT UNIQUE NOT NULL"
            ");";

        transaction.exec(sqlCreateClients);

        std::string sqlCreatePhones =
            "CREATE TABLE IF NOT EXISTS phones ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "client_id INTEGER NOT NULL,"
            "phone_number TEXT NOT NULL,"
            "FOREIGN KEY (client_id) REFERENCES clients(id) ON DELETE CASCADE,"
            "UNIQUE(client_id, phone_number)"
            ");";

        transaction.exec(sqlCreatePhones);
    }

    int addClient(const std::string& firstName, const std::string& lastName,
        const std::string& email, const std::vector<std::string>& phones = {}) 
    {
        // SQL запрос с "INSERT" для добавления клиента
        std::string sqlInsert = "INSERT INTO clients (first_name, last_name, email) VALUES ('" +
            escapeString(firstName) + "', '" +
            escapeString(lastName) + "', '" +
            escapeString(email) + "');";

        transaction.exec(sqlInsert);

        std::string sqlLastId = "SELECT last_insert_rowid();";
        auto result = transaction.query(sqlLastId);
        int clientId = std::stoi(result[0][0]);

        for (const auto& phone : phones) 
        {
            addPhone(clientId, phone);
        }

        return clientId;
    }

    
    void addPhone(int clientId, const std::string& phone) 
    {
            std::string sqlInsert = "INSERT INTO phones (client_id, phone_number) VALUES (" +
            std::to_string(clientId) + ", '" +
            escapeString(phone) + "');";

        transaction.exec(sqlInsert);
    }

        void updateClient(int clientId, const std::string& firstName,
        const std::string& lastName, const std::string& email) 
        {
    
        std::string sqlUpdate = "UPDATE clients SET first_name = '" + escapeString(firstName) +
            "', last_name = '" + escapeString(lastName) +
            "', email = '" + escapeString(email) +
            "' WHERE id = " + std::to_string(clientId) + ";";

        transaction.exec(sqlUpdate);
    }

        void deletePhone(int clientId, const std::string& phone) 
        {
            std::string sqlDelete = "DELETE FROM phones WHERE client_id = " +
            std::to_string(clientId) +
            " AND phone_number = '" + escapeString(phone) + "';";

        transaction.exec(sqlDelete);
    }

        void deleteClient(int clientId) 
        {
            std::string sqlDelete = "DELETE FROM clients WHERE id = " + std::to_string(clientId) + ";";

        transaction.exec(sqlDelete);
    }

       std::vector<std::vector<std::string>> findClients(const std::string& searchTerm) 
       {
               std::string sqlSelect =
            "SELECT DISTINCT c.id, c.first_name, c.last_name, c.email, "
            "GROUP_CONCAT(p.phone_number, ', ') as phones "
            "FROM clients c "
            "LEFT JOIN phones p ON c.id = p.client_id "
            "WHERE c.first_name LIKE '%" + escapeString(searchTerm) + "%' "
            "OR c.last_name LIKE '%" + escapeString(searchTerm) + "%' "
            "OR c.email LIKE '%" + escapeString(searchTerm) + "%' "
            "OR p.phone_number LIKE '%" + escapeString(searchTerm) + "%' "
            "GROUP BY c.id "
            "ORDER BY c.id;";

        return transaction.query(sqlSelect);
    }

        std::vector<std::vector<std::string>> getAllClients() 
        {
             std::string sqlSelect =
            "SELECT c.id, c.first_name, c.last_name, c.email, "
            "GROUP_CONCAT(p.phone_number, ', ') as phones "
            "FROM clients c "
            "LEFT JOIN phones p ON c.id = p.client_id "
            "GROUP BY c.id "
            "ORDER BY c.id;";

        return transaction.query(sqlSelect);
    }

        void printClient(const std::vector<std::string>& client) 
        {
        std::cout << "ID: " << client[0] << std::endl;
        std::cout << "Name: " << client[1] << " " << client[2] << std::endl;
        std::cout << "Email: " << client[3] << std::endl;
        std::cout << "Phones: " << (client[4].empty() ? "No phones" : client[4]) << std::endl;
        std::cout << "------------------------" << std::endl;
    }
};

int main() 
{
    try 
    {
        ClientManager manager("test_clients.db");

        std::cout << "=== Client Management System Demo ===" << std::endl << std::endl;

    
        std::cout << "1. Adding new clients (using INSERT):" << std::endl;
        int id1 = manager.addClient("John", "Doe", "john.doe@example.com", { "+1234567890", "+0987654321" });
        std::cout << "Added client John Doe with ID: " << id1 << std::endl;

        int id2 = manager.addClient("Jane", "Smith", "jane.smith@example.com", { "+1122334455" });
        std::cout << "Added client Jane Smith with ID: " << id2 << std::endl;

        int id3 = manager.addClient("Bob", "Johnson", "bob.johnson@example.com");
        std::cout << "Added client Bob Johnson with ID: " << id3 << std::endl;
        std::cout << std::endl;

        std::cout << "2. All clients (using SELECT):" << std::endl;
        auto allClients = manager.getAllClients();
        for (const auto& client : allClients) {
            manager.printClient(client);
        }

        std::cout << "3. Adding phone to Bob Johnson (using INSERT):" << std::endl;
        manager.addPhone(id3, "+9988776655");
        std::cout << "Added phone +9988776655 to Bob Johnson" << std::endl;
        manager.addPhone(id3, "+1122334455");
        std::cout << "Added phone +1122334455 to Bob Johnson" << std::endl << std::endl;

        std::cout << "4. Updating Jane Smith's data (using UPDATE):" << std::endl;
        manager.updateClient(id2, "Jane", "Brown", "jane.brown@example.com");
        std::cout << "Updated Jane Smith to Jane Brown" << std::endl << std::endl;

        std::cout << "5. Searching for clients with 'john' (using SELECT with LIKE):" << std::endl;
        auto searchResults = manager.findClients("john");
        for (const auto& client : searchResults) 
        {
            manager.printClient(client);
        }

        std::cout << "6. Searching for clients with '555' (using SELECT with LIKE):" << std::endl;
        searchResults = manager.findClients("555");
        for (const auto& client : searchResults) 
        {
            manager.printClient(client);
        }

        std::cout << "7. Searching for clients with 'brown' (using SELECT with LIKE):" << std::endl;
        searchResults = manager.findClients("brown");
        for (const auto& client : searchResults) 
        {
            manager.printClient(client);
        }
        std::cout << std::endl;

        std::cout << "8. Deleting phone from John Doe (using DELETE):" << std::endl;
        manager.deletePhone(id1, "+0987654321");
        std::cout << "Deleted phone +0987654321 from John Doe" << std::endl << std::endl;

        std::cout << "9. Updated clients after phone deletion (using SELECT):" << std::endl;
        allClients = manager.getAllClients();
        for (const auto& client : allClients) 
        {
            manager.printClient(client);
        }

        std::cout << "10. Deleting Bob Johnson (using DELETE with CASCADE):" << std::endl;
        manager.deleteClient(id3);
        std::cout << "✓ Deleted Bob Johnson and all his phones" << std::endl << std::endl;

        std::cout << "11. Final client list:" << std::endl;
        allClients = manager.getAllClients();
        for (const auto& client : allClients) 
        {
            manager.printClient(client);
        }

        std::cout << "12. Demonstrating transaction safety:" << std::endl;
        try 
        {
            manager.addClient("Test", "User", "duplicate@example.com");
            manager.addClient("Test2", "User2", "duplicate@example.com"); 
        }
        catch (const std::exception& e) 
        {
            std::cout << "Transaction error handled: " << e.what() << std::endl;
        }

    }
    catch (const std::exception& e) 
    {
        std::cerr << "Fatal Error: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "\n=== Demo completed successfully ===" << std::endl;
    return EXIT_SUCCESS;
}