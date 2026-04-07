#include <iostream>
#include <string>
#include <vector>
#include <stdexcept>

//Abstract interfaces

class ITransactionBase 
{
public:
    virtual ~ITransactionBase() = default;
    virtual void exec(const std::string& sql) = 0;
    virtual std::vector<std::vector<std::string>> query(const std::string& sql) = 0;
};

class IClientManager 
{
public:
    virtual ~IClientManager() = default;
    virtual void createTables() = 0;
    virtual int addClient(const std::string& firstName, const std::string& lastName,
        const std::string& email, const std::vector<std::string>& phones = {}) = 0;
    virtual void addPhone(int clientId, const std::string& phone) = 0;
    virtual void updateClient(int clientId, const std::string& firstName,
        const std::string& lastName, const std::string& email) = 0;
    virtual void deletePhone(int clientId, const std::string& phone) = 0;
    virtual void deleteClient(int clientId) = 0;
    virtual std::vector<std::vector<std::string>> findClients(const std::string& searchTerm) = 0;
    virtual std::vector<std::vector<std::string>> getAllClients() = 0;
    virtual void printClient(const std::vector<std::string>& client) = 0;
};

//PostgreSQL Realisation

#ifdef USE_POSTGRESQL
#include <libpq-fe.h>

class PostgreSQLTransaction : public ITransactionBase 
{
private:
    PGconn* conn;

public:
    PostgreSQLTransaction(PGconn* connection) : conn(connection) {}

    void exec(const std::string& sql) override 
    {
        PGresult* res = PQexec(conn, sql.c_str());

        if (PQresultStatus(res) != PGRES_COMMAND_OK) 
        {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("SQL error: " + error);
        }
        PQclear(res);
    }

    std::vector<std::vector<std::string>> query(const std::string& sql) override 
    {
        std::vector<std::vector<std::string>> results;
        PGresult* res = PQexec(conn, sql.c_str());

        if (PQresultStatus(res) != PGRES_TUPLES_OK) 
        {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Query error: " + error);
        }

        int rows = PQntuples(res);
        int cols = PQnfields(res);

        for (int i = 0; i < rows; i++) 
        {
            std::vector<std::string> row;
            for (int j = 0; j < cols; j++) {
                row.push_back(PQgetvalue(res, i, j));
            }
            results.push_back(row);
        }

        PQclear(res);
        return results;
    }
};

class PostgreSQLClientManager : public IClientManager 
{
private:
    PGconn* conn;
    std::unique_ptr<PostgreSQLTransaction> transaction;

    std::string escapeString(const std::string& str) 
    {
        size_t len = str.length() * 2 + 1;
        char* escaped = new char[len];
        PQescapeStringConn(conn, escaped, str.c_str(), str.length(), nullptr);
        std::string result(escaped);
        delete[] escaped;
        return result;
    }

    bool clientExists(int clientId) 
    {
        std::string sql = "SELECT id FROM clients WHERE id = " + std::to_string(clientId) + ";";
        auto result = transaction->query(sql);
        return !result.empty();
    }

public:
    PostgreSQLClientManager(const std::string& conninfo) 
    {
        conn = PQconnectdb(conninfo.c_str());

        if (PQstatus(conn) != CONNECTION_OK) 
        {
            std::string error = PQerrorMessage(conn);
            PQfinish(conn);
            throw std::runtime_error("Connection failed: " + error);
        }

        transaction = std::make_unique<PostgreSQLTransaction>(conn);
        createTables();
    }

    ~PostgreSQLClientManager() 
    {
        if (conn) {
            PQfinish(conn);
        }
    }

    void createTables() override 
    {
        std::string sqlCreateClients =
            "CREATE TABLE IF NOT EXISTS clients ("
            "id SERIAL PRIMARY KEY,"
            "first_name VARCHAR(100) NOT NULL,"
            "last_name VARCHAR(100) NOT NULL,"
            "email VARCHAR(255) UNIQUE NOT NULL"
            ");";
        transaction->exec(sqlCreateClients);

        std::string sqlCreatePhones =
            "CREATE TABLE IF NOT EXISTS phones ("
            "id SERIAL PRIMARY KEY,"
            "client_id INTEGER NOT NULL,"
            "phone_number VARCHAR(50) NOT NULL,"
            "FOREIGN KEY (client_id) REFERENCES clients(id) ON DELETE CASCADE,"
            "UNIQUE(client_id, phone_number)"
            ");";
        transaction->exec(sqlCreatePhones);
    }

    int addClient(const std::string& firstName, const std::string& lastName,
        const std::string& email, const std::vector<std::string>& phones = {}) override 
    {

        std::string sqlInsert = "INSERT INTO clients (first_name, last_name, email) VALUES ('" +
            escapeString(firstName) + "', '" +
            escapeString(lastName) + "', '" +
            escapeString(email) + "') RETURNING id;";

        auto result = transaction->query(sqlInsert);
        int clientId = std::stoi(result[0][0]);

        for (const auto& phone : phones) 
        {
            addPhone(clientId, phone);
        }

        return clientId;
    }

    void addPhone(int clientId, const std::string& phone) override 
    {
        if (!clientExists(clientId)) {
            throw std::runtime_error("Client not found");
        }

        std::string sqlInsert = "INSERT INTO phones (client_id, phone_number) VALUES (" +
            std::to_string(clientId) + ", '" +
            escapeString(phone) + "');";
        transaction->exec(sqlInsert);
    }

    void updateClient(int clientId, const std::string& firstName,
        const std::string& lastName, const std::string& email) override 
    {

        if (!clientExists(clientId)) {
            throw std::runtime_error("Client not found");
        }

        std::string sqlUpdate = "UPDATE clients SET first_name = '" + escapeString(firstName) +
            "', last_name = '" + escapeString(lastName) +
            "', email = '" + escapeString(email) +
            "' WHERE id = " + std::to_string(clientId) + ";";
        transaction->exec(sqlUpdate);
    }

    void deletePhone(int clientId, const std::string& phone) override 
    {
        std::string sqlDelete = "DELETE FROM phones WHERE client_id = " +
            std::to_string(clientId) +
            " AND phone_number = '" + escapeString(phone) + "';";
        transaction->exec(sqlDelete);
    }

    void deleteClient(int clientId) override 
    {
        if (!clientExists(clientId)) {
            throw std::runtime_error("Client not found");
        }

        std::string sqlDelete = "DELETE FROM clients WHERE id = " + std::to_string(clientId) + ";";
        transaction->exec(sqlDelete);
    }

    std::vector<std::vector<std::string>> findClients(const std::string& searchTerm) override 
    {
        std::string sqlSelect =
            "SELECT DISTINCT c.id, c.first_name, c.last_name, c.email, "
            "COALESCE(STRING_AGG(p.phone_number, ', '), 'No phones') as phones "
            "FROM clients c "
            "LEFT JOIN phones p ON c.id = p.client_id "
            "WHERE c.first_name ILIKE '%" + escapeString(searchTerm) + "%' "
            "OR c.last_name ILIKE '%" + escapeString(searchTerm) + "%' "
            "OR c.email ILIKE '%" + escapeString(searchTerm) + "%' "
            "OR p.phone_number ILIKE '%" + escapeString(searchTerm) + "%' "
            "GROUP BY c.id "
            "ORDER BY c.id;";

        return transaction->query(sqlSelect);
    }

    std::vector<std::vector<std::string>> getAllClients() override 
    {
        std::string sqlSelect =
            "SELECT c.id, c.first_name, c.last_name, c.email, "
            "COALESCE(STRING_AGG(p.phone_number, ', '), 'No phones') as phones "
            "FROM clients c "
            "LEFT JOIN phones p ON c.id = p.client_id "
            "GROUP BY c.id "
            "ORDER BY c.id;";

        return transaction->query(sqlSelect);
    }

    void printClient(const std::vector<std::string>& client) override 
    {
        std::cout << "ID: " << client[0] << std::endl;
        std::cout << "Name: " << client[1] << " " << client[2] << std::endl;
        std::cout << "Email: " << client[3] << std::endl;
        std::cout << "Phones: " << client[4] << std::endl;
        std::cout << "------------------------" << std::endl;
    }
};

#endif

int main(int argc, char** argv) 
{
    try 
    {
#ifdef USE_POSTGRESQL
        std::string conninfo = "host=localhost port=5432 dbname=postgres user=postgres password=1234";
        PostgreSQLClientManager manager(conninfo);

        std::cout << "=== Client Management System with PostgreSQL ===" << std::endl << std::endl;

        // 1. Добавление новых клиентов
        std::cout << "1. Adding new clients:" << std::endl;
        int id1 = manager.addClient("John", "Doe", "john.doe@example.com", { "+1234567890", "+0987654321" });
        std::cout << "✓ Added client John Doe with ID: " << id1 << std::endl;

        int id2 = manager.addClient("Jane", "Smith", "jane.smith@example.com", { "+1122334455" });
        std::cout << "✓ Added client Jane Smith with ID: " << id2 << std::endl;

        int id3 = manager.addClient("Bob", "Johnson", "bob.johnson@example.com");
        std::cout << "✓ Added client Bob Johnson with ID: " << id3 << std::endl;

        std::cout << std::endl;

        // 2. Вывод всех клиентов
        std::cout << "2. All clients:" << std::endl;
        auto allClients = manager.getAllClients();
        for (const auto& client : allClients) {
            manager.printClient(client);
        }

        // 3. Добавление телефона
        std::cout << "3. Adding phone to Bob Johnson:" << std::endl;
        manager.addPhone(id3, "+9988776655");
        std::cout << "✓ Added phone +9988776655 to Bob Johnson" << std::endl;
        manager.addPhone(id3, "+1122334455");
        std::cout << "✓ Added phone +1122334455 to Bob Johnson" << std::endl << std::endl;

        // 4. Изменение данных
        std::cout << "4. Updating Jane Smith's data:" << std::endl;
        manager.updateClient(id2, "Jane", "Brown", "jane.brown@example.com");
        std::cout << "✓ Updated Jane Smith to Jane Brown" << std::endl << std::endl;

        // 5. Поиск
        std::cout << "5. Searching for clients with 'john':" << std::endl;
        auto searchResults = manager.findClients("john");
        for (const auto& client : searchResults) {
            manager.printClient(client);
        }

        std::cout << "6. Searching for clients with '555':" << std::endl;
        searchResults = manager.findClients("555");
        for (const auto& client : searchResults) {
            manager.printClient(client);
        }

        std::cout << "7. Searching for clients with 'brown':" << std::endl;
        searchResults = manager.findClients("brown");
        for (const auto& client : searchResults) {
            manager.printClient(client);
        }
        std::cout << std::endl;

        // 6. Удаление телефона
        std::cout << "8. Deleting phone from John Doe:" << std::endl;
        manager.deletePhone(id1, "+0987654321");
        std::cout << "✓ Deleted phone +0987654321 from John Doe" << std::endl << std::endl;

        // 7. Обновленный список
        std::cout << "9. Updated clients after phone deletion:" << std::endl;
        allClients = manager.getAllClients();
        for (const auto& client : allClients) {
            manager.printClient(client);
        }

        // 8. Удаление клиента
        std::cout << "10. Deleting Bob Johnson:" << std::endl;
        manager.deleteClient(id3);
        std::cout << "✓ Deleted Bob Johnson and all his phones" << std::endl << std::endl;

        // 9. Финальный список
        std::cout << "11. Final client list:" << std::endl;
        allClients = manager.getAllClients();
        for (const auto& client : allClients) {
            manager.printClient(client);
        }

#else
        std::cout << "Please compile with -DUSE_POSTGRESQL flag" << std::endl;
        std::cout << "Example: g++ -std=c++11 main.cpp -o main -lpq -DUSE_POSTGRESQL" << std::endl;
#endif

    }
    catch (const std::exception& e) 
    {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "\n=== Demo completed successfully ===" << std::endl;
    return EXIT_SUCCESS;
}